// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// SPICE/CDL element cards (lvs-netlist-input "SPICE primitive device
// cards", "SPICE subcircuit calls and placeholders"). The primitive cards
// are driven by one table: terminals, model position, value token, model
// cell ports, class and properties of interest.
//
// Owner: LVSREAD.

#include <algorithm>
#include <array>
#include <span>
#include <utility>

#include "hefesto/lvs/net/expression.hpp"
#include "hefesto/lvs/net/names.hpp"
#include "hefesto/lvs/net/si_value.hpp"
#include "hefesto/lvs/read/codes.hpp"
#include "lvs/read/spice_reader.hpp"

namespace hefesto::lvs::spice {

namespace codes = read_codes;

namespace {

struct PropertySpec {
  std::string_view key;
  PropertyType type;
  double tolerance;
  std::string_view default_value;
};

// R3-10 g (approved 2026-11-28; NG-SET-03, -05, NG-READ-06): W before L.
constexpr std::array<PropertySpec, 3> kMosProperties{{
    {"W", PropertyType::real, 0.01, "0"},
    {"L", PropertyType::real, 0.01, "0"},
    {"M", PropertyType::integer, 0.0, "1"},
}};
constexpr std::array<PropertySpec, 2> kValueProperties{{
    {"value", PropertyType::value, 0.01, "0"},
    {"M", PropertyType::integer, 0.0, "1"},
}};
constexpr std::array<PropertySpec, 1> kMultiplier{{{"M", PropertyType::integer, 0.0, "1"}}};
constexpr std::array<PropertySpec, 1> kBuiltinPrimitive{{{"value", PropertyType::real, 0.01, "0"}}};

struct CardSpec {
  char letter;
  std::size_t terminals;
  bool model_first;  // the token after the terminals is the model (M, Q, D)
  bool takes_value;  // a number or expression token is property `value`
  std::array<std::string_view, 4> ports;
  DeviceClass device_class;
  std::string_view default_model;  // empty: a model is required
  std::span<const PropertySpec> properties;
  std::string_view kind;  // the device of the wrong-port-count message, with its article (R3-7 j)
  bool fixed_model;       // a model token is ignored (V, I, E; R3-7 i)
};

// L and T cards without a model use `l` and `t`; V, I and E cards always use
// `vsrc`, `isrc` and `vcvs` (R3-7 i, approved 2026-11-28; NG-READ-06).
const std::array<CardSpec, 10> kCards{{
    {'M', 4, true, false, {"drain", "gate", "source", "bulk"}, DeviceClass::fet, "", kMosProperties, "a MOSFET", false},
    {'Q', 3, true, false, {"collector", "base", "emitter", ""}, DeviceClass::bjt, "", kMultiplier, "a BJT", false},
    {'D', 2, true, false, {"anode", "cathode", "", ""}, DeviceClass::diode, "", kMultiplier, "a diode", false},
    {'C', 2, false, true, {"top", "bottom", "", ""}, DeviceClass::capacitor, "c", kValueProperties, "a capacitor",
     false},
    {'R', 2, false, true, {"end_a", "end_b", "", ""}, DeviceClass::resistor, "r", kValueProperties, "a resistor",
     false},
    {'L', 2, false, true, {"end_a", "end_b", "", ""}, DeviceClass::inductor, "l", kMultiplier, "an inductor", false},
    {'T', 4, false, false, {"node1", "node2", "node3", "node4"}, DeviceClass::xline, "t", kMultiplier,
     "a transmission line", false},
    {'V', 2, false, true, {"pos", "neg", "", ""}, DeviceClass::vsource, "vsrc", kMultiplier, "a voltage source", true},
    {'I', 2, false, true, {"pos", "neg", "", ""}, DeviceClass::isource, "isrc", kMultiplier, "a current source", true},
    {'E', 4, false, true, {"pos", "neg", "ctrlp", "ctrln"}, DeviceClass::module, "vcvs", kMultiplier,
     "a controlled voltage source", true},
}};

char upper(char c) noexcept {
  return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
}

const CardSpec& card_spec(char letter) {
  for (const auto& spec : kCards) {
    if (spec.letter == upper(letter)) {
      return spec;
    }
  }
  return kCards.front();  // unreachable: process() dispatches only these letters
}

struct ParsedCard {
  std::vector<std::string_view> nodes;
  std::string model;
  bool default_model = false;
  PropertyRecord record;
};

/// Splits `key=value`; nullopt when the token has no `=` after its first byte.
std::optional<Property> key_value(std::string_view token) {
  const auto eq = token.find('=');
  if (eq == std::string_view::npos || eq == 0) {
    return std::nullopt;
  }
  return Property{std::string{token.substr(0, eq)}, std::string{token.substr(eq + 1)}};
}

/// Whether `token` is the card's value: the first number or expression
/// before any model (a CDL `$[name]` model does not count), on a card that
/// takes a value.
bool is_value_token(const CardSpec& spec, bool value_seen, bool model_seen, const std::string& token) {
  return spec.takes_value && !value_seen && !model_seen && (is_si_number(token) || is_expression_text(token));
}

/// A CDL model token `$[name]`.
bool is_cdl_model(std::string_view token) noexcept {
  return token.starts_with("$[") && token.ends_with(']') && token.size() > 3;
}

/// R6-6 (A), approved 2026-12-01: the model a CDL `$[name]` token names.
/// netgen-compat ON the whole token, brackets kept (NG-READ-06 lists the
/// class `$[rpoly]`); OFF the CDL meaning, `name`. Either way the token
/// does not stop a later value token.
std::string cdl_model(std::string_view token, bool netgen_compat) {
  return std::string{netgen_compat ? token : token.substr(2, token.size() - 3)};
}

/// Gives a card without a model the table's default; false when the card
/// needs a model.
bool take_default_model(ParsedCard& card, const CardSpec& spec) {
  if (spec.default_model.empty()) {
    return false;
  }
  card.model = spec.default_model;
  card.default_model = true;
  return true;
}

/// The terminals, model, value and key=value properties of a primitive
/// card; nullopt when it is badly formed.
std::optional<ParsedCard> parse_card(const CardSpec& spec, const Tokens& tokens, bool netgen_compat) {
  if (tokens.size() < 1 + spec.terminals) {
    return std::nullopt;
  }
  ParsedCard card;
  for (std::size_t i = 1; i <= spec.terminals; ++i) {
    card.nodes.emplace_back(tokens[i]);
  }
  bool value_seen = false;
  std::string ignored;  // a model token on a card whose model is fixed
  std::string& model = spec.fixed_model ? ignored : card.model;
  bool plain_model = false;  // a model token other than `$[name]` was read
  for (std::size_t i = 1 + spec.terminals; i < tokens.size(); ++i) {
    const std::string& token = tokens[i];
    if (is_cdl_model(token)) {
      model = cdl_model(token, netgen_compat);
    } else if (auto property = key_value(token)) {
      card.record.push_back(std::move(*property));
    } else if (spec.model_first && model.empty()) {
      model = token;
      plain_model = true;
    } else if (is_value_token(spec, value_seen, plain_model, token)) {
      card.record.push_back(Property{"value", token});
      value_seen = true;
    } else if (model.empty()) {
      model = token;
      plain_model = true;
    }
  }
  if (card.model.empty() && !take_default_model(card, spec)) {
    return std::nullopt;
  }
  return card;
}

/// Adds the ports and properties of interest of the table to a new model
/// cell. The built-in primitives `r` and `c` hold only {value double 0.01}
/// (R3-10 g, approved 2026-11-28; NG-READ-06 shows both).
void fill_model(Cell& model, const CardSpec& spec, bool default_model) {
  for (std::size_t i = 0; i < spec.terminals; ++i) {
    model.ports.push_back(Port{std::string{spec.ports.at(i)}, model.add_net(std::string{spec.ports.at(i)}), false});
  }
  const bool builtin = default_model && (spec.letter == 'R' || spec.letter == 'C');
  const auto properties = builtin ? std::span<const PropertySpec>{kBuiltinPrimitive} : spec.properties;
  for (const auto& property : properties) {
    model.properties.push_back(
        PropertyDef{std::string{property.key}, property.type, property.tolerance, std::string{property.default_value}});
  }
}

/// A new placeholder cell for a call with `nodes` connections: ports `1` …
/// `k` (one proxy port when k = 0) and the property of interest `M`.
void shape_placeholder(Cell& placeholder, std::size_t nodes) {
  placeholder.flags.placeholder = true;
  for (std::size_t i = 0; i < nodes; ++i) {
    const std::string pin = std::to_string(i + 1);
    placeholder.ports.push_back(Port{pin, placeholder.add_net(pin), false});
  }
  if (nodes == 0) {
    placeholder.ports.push_back(Port{"", placeholder.add_net(""), true});
  }
  placeholder.properties.push_back(PropertyDef{"M", PropertyType::integer, 0.0, "1"});
}

/// R3-10 g (approved 2026-11-28; NG-PDK-01): each `key=value` parameter of a
/// call to a placeholder that the placeholder does not define yet becomes a
/// property of interest: type string, tolerance 0, no default. Every call
/// adds its new keys, not only the one that created the placeholder.
void add_placeholder_keys(Cell& placeholder, const PropertyRecord& parameters) {
  for (const auto& parameter : parameters) {
    const bool known = std::any_of(placeholder.properties.begin(), placeholder.properties.end(),
                                   [&](const PropertyDef& def) { return names_equal(def.key, parameter.key, true); });
    if (!known) {
      placeholder.properties.push_back(PropertyDef{parameter.key, PropertyType::string, 0.0, {}});
    }
  }
}

/// M9 R11: records the keys of `parameters` that `klass` does not hold as
/// properties of interest (Cell::call_keys); returns them in order.
std::vector<std::string> note_call_keys(Cell& klass, const PropertyRecord& parameters) {
  std::vector<std::string> undeclared;
  for (const auto& parameter : parameters) {
    const auto same = [&parameter](std::string_view key) { return names_equal(key, parameter.key, true); };
    if (std::any_of(klass.properties.begin(), klass.properties.end(),
                    [&same](const PropertyDef& def) { return same(def.key); })) {
      continue;
    }
    undeclared.push_back(parameter.key);
    if (std::none_of(klass.call_keys.begin(), klass.call_keys.end(), same)) {
      klass.call_keys.push_back(parameter.key);
    }
  }
  return undeclared;
}

}  // namespace

diag::Status SpiceReader::primitive(FileState& file, const Tokens& tokens) {
  const CardSpec& spec = card_spec(tokens.front().front());
  if (options().ignore_rc && (spec.letter == 'C' || spec.letter == 'R')) {
    return diag::Done{};
  }
  auto card = parse_card(spec, tokens, options().netgen_compat);
  if (!card) {
    warn(file, codes::kBadlyFormed, "Badly formed line in input.");
    return diag::Done{};
  }
  auto model_id = db().find_cell(card->model, file_number());
  if (model_id && cell(*model_id).ports.size() != spec.terminals) {
    warn(file, codes::kBadlyFormed,
         "Device \"" + card->model + "\" has wrong number of ports for " + std::string{spec.kind} + ".");
    warn(file, codes::kBadlyFormed, "Badly formed line in input.");
    return diag::Done{};
  }
  if (!model_id) {
    model_id = new_cell(card->model, spec.device_class);
    fill_model(cell(*model_id), spec, card->default_model);
  }
  if (auto status = add_device(file); !status) {
    return status;
  }
  const CellId owner = current_cell();
  Instance instance;
  instance.cell = *model_id;
  instance.name = card->model + ":" + tokens.front().substr(1);
  for (const auto node : card->nodes) {
    instance.connections.push_back(cell(owner).net_named(node));
  }
  static_cast<void>(note_call_keys(cell(*model_id), card->record));
  instance.properties.push_back(std::move(card->record));
  cell(owner).instances.push_back(std::move(instance));
  return diag::Done{};
}

namespace {

struct CallParts {
  std::vector<std::string> positional;
  PropertyRecord parameters;
};

}  // namespace

diag::Status SpiceReader::call(FileState& file, const Tokens& tokens) {
  CallParts parts;
  bool in_parameters = false;
  for (std::size_t i = 1; i < tokens.size(); ++i) {
    const std::string& token = tokens[i];
    if (token == "/" || keyword_equal(token, "params:")) {
      continue;
    }
    auto property = key_value(token);
    if (in_parameters && !property) {
      warn(file, codes::kNotParameter, "Token \"" + token + "\" is not a parameter!");
    } else if (property && (in_parameters || !db().find_cell_exact(token, file_number()))) {
      in_parameters = true;
      parts.parameters.push_back(std::move(*property));
    } else {
      parts.positional.push_back(token);
    }
  }
  if (parts.positional.empty()) {
    warn(file, codes::kBadlyFormed, "Badly formed line in input.");
    return diag::Done{};
  }
  std::string class_name = std::move(parts.positional.back());
  parts.positional.pop_back();
  if (class_name.starts_with('/') && class_name.size() > 1) {
    class_name.erase(0, 1);
  }
  if (const auto self = defining(); self && names_equal(cell(*self).name, class_name, case_insensitive())) {
    return error(file, codes::kSelfInstance, "Fatal: Class \"" + class_name + "\" is instanced inside of itself!");
  }
  for (const auto& entry : options().ignore) {
    if (!names_equal(entry.name, class_name, case_insensitive())) {
      continue;
    }
    if (entry.kind == IgnoredClass::Kind::class_) {
      note(file, codes::kIgnoredCall, "Class '" + class_name + "' instanced in input but is being ignored.");
      return diag::Done{};
    }
    bool shorted = !parts.positional.empty();
    for (const auto& node : parts.positional) {
      shorted = shorted && names_equal(node, parts.positional.front(), true);
    }
    if (shorted) {
      note(file, codes::kIgnoredCall, "Instance of '" + class_name + "' is shorted, ignoring.");
      return diag::Done{};
    }
  }
  return add_call(file, tokens.front().substr(1), class_name, parts.positional, std::move(parts.parameters));
}

diag::Status SpiceReader::add_call(FileState& file, const std::string& name, const std::string& class_name,
                                   const std::vector<std::string>& nodes, PropertyRecord parameters) {
  auto class_id = db().find_cell(class_name, file_number());
  if (!class_id) {
    // netgen-compat ON: the two lines are not counted as warnings, so they
    // add no `File <f> read with <n> warnings.` summary (no NG-* capture
    // prints one; proposed row R10-LVS-2). OFF counts them.
    const auto report = [&](std::string text) {
      options_.netgen_compat ? note(file, codes::kUndefinedCell, std::move(text))
                             : warn(file, codes::kUndefinedCell, std::move(text));
    };
    report("Call to undefined subcircuit " + class_name);
    report("Creating placeholder cell definition.");
    class_id = new_cell(class_name, DeviceClass::module);
    shape_placeholder(cell(*class_id), nodes.size());
  }
  if (cell(*class_id).flags.placeholder) {
    add_placeholder_keys(cell(*class_id), parameters);
  } else if (!is_primitive(cell(*class_id).device_class)) {
    // M9 R11: a parameter the subcircuit's definition does not declare
    // (NG-HIER-13, NG-READ-14; row R11-LVS-6), not counted.
    for (const auto& key : note_call_keys(cell(*class_id), parameters)) {
      note(file, codes::kUndeclaredParameter,
           "Warning:  Property " + key + " passed to cell " + cell(*class_id).name +
               " which does not define a default.");
    }
  }
  const Cell& klass = cell(*class_id);
  const bool proxy_only = klass.ports.size() == 1 && klass.ports.front().proxy;
  const std::size_t expected = proxy_only ? 0 : klass.ports.size();
  const std::string instance_name =
      name_starts_with(name, class_name, case_insensitive()) ? "/" + name : class_name + ":" + name;
  if (nodes.size() != expected) {
    warn(file, codes::kParameterMismatch,
         "Parameter list mismatch in " + instance_name + ": " +
             (nodes.size() > expected ? "Too many parameters in call!" : "Not enough parameters in call!"));
  }
  if (auto status = add_device(file); !status) {
    return status;
  }
  const std::size_t ports = klass.ports.size();
  const CellId owner = current_cell();
  Instance instance;
  instance.cell = *class_id;
  instance.name = instance_name;
  for (std::size_t i = 0; i < nodes.size() && i < ports; ++i) {
    instance.connections.push_back(cell(owner).net_named(nodes[i]));
  }
  instance.connections.resize(ports, kNoNet);
  instance.properties.push_back(std::move(parameters));
  cell(owner).instances.push_back(std::move(instance));
  note_global_nets(file, *class_id, instance_name, owner);
  return diag::Done{};
}

void SpiceReader::note_global_nets(const FileState& file, CellId klass, const std::string& instance, CellId owner) {
  // R14-LVS-8, netgen-compat ON (NG-HIER-09): one line per global net the
  // called subcircuit uses but has no port for; not counted. OFF: nothing.
  if (!options_.netgen_compat || is_primitive(cell(klass).device_class)) {
    return;
  }
  const Cell& called = cell(klass);
  for (NetId net = 1; net <= called.nets.size(); ++net) {
    const bool port = std::any_of(called.ports.begin(), called.ports.end(), [net](const Port& p) { return p.net == net; });
    if (called.net(net).global && !port) {
      note(file, codes::kGlobalNotPassed,
           "No node '" + instance + "/" + called.net(net).name + "' found in current cell '" + cell(owner).name + "'");
    }
  }
}

}  // namespace hefesto::lvs::spice
