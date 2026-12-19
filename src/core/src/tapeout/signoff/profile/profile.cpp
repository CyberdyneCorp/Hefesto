// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The interim checklist profile reader and validator (spec "Checklist
// profiles", "KLayout deck invocation and report import", "Sign-off input
// safety and limits"; design D4, Q-TAPEOUT-61, -63, -65). The JSON field
// names are the program profile's (m13-tapeout-shuttle "Program profile
// format"); unknown keys are ignored. The size cap is checked before
// parsing and the nesting depth before the parser runs.
//
// Owner: MODEL.

#include "hefesto/tapeout/signoff/profile/profile.hpp"

#include <algorithm>
#include <charconv>
#include <set>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/tapeout/signoff/profile/program.hpp"
#include "hefesto/tapeout/signoff/run/order.hpp"
#include "tapeout/signoff/model/json_text.hpp"
#include "tapeout/signoff/model/codes.hpp"

namespace hefesto::tapeout::signoff {

namespace {

using Json = nlohmann::ordered_json;  // file order of the -rd variables

// A refusal while reading: thrown inside this file only, caught by parse_profile.
struct Refusal {
  std::string_view code;
  std::string text;
};

[[noreturn]] void refuse(std::string_view code, std::string text) {
  throw Refusal{code, std::move(text)};
}

[[noreturn]] void schema(const std::string& path, std::string_view what) {
  refuse(profile_codes::kSchema, path + ": " + std::string{what});
}

std::string join(const std::string& path, std::string_view key) {
  return path.empty() ? std::string{key} : path + "." + std::string{key};
}

std::string index(const std::string& path, std::size_t i) {
  return path + "[" + std::to_string(i) + "]";
}

const Json* member(const Json& object, std::string_view key) {
  const auto it = object.find(std::string{key});
  return it == object.end() || it->is_null() ? nullptr : &*it;
}

// `path` is taken by value: GCC's -Wdangling-reference flags a returned
// reference when a temporary is bound to a reference parameter.
const Json& require_object(const Json& value, std::string_view path) {
  if (!value.is_object()) {
    schema(std::string{path}, "expected an object");
  }
  return value;
}

std::string string_value(const Json& value, const std::string& path) {
  if (!value.is_string()) {
    schema(path, "expected a string");
  }
  return value.get<std::string>();
}

std::optional<std::string> optional_string(const Json& object, std::string_view key, const std::string& path) {
  const Json* value = member(object, key);
  return value == nullptr ? std::nullopt : std::optional{string_value(*value, join(path, key))};
}

std::string string_or_empty(const Json& object, std::string_view key, const std::string& path) {
  return optional_string(object, key, path).value_or(std::string{});
}

bool bool_or(const Json& object, std::string_view key, const std::string& path, bool fallback) {
  const Json* value = member(object, key);
  if (value == nullptr) {
    return fallback;
  }
  if (!value->is_boolean()) {
    schema(join(path, key), "expected true or false");
  }
  return value->get<bool>();
}

std::vector<std::string> string_list(const Json& object, std::string_view key, const std::string& path) {
  std::vector<std::string> out;
  const Json* value = member(object, key);
  if (value == nullptr) {
    return out;
  }
  if (!value->is_array()) {
    schema(join(path, key), "expected an array of strings");
  }
  for (std::size_t i = 0; i < value->size(); ++i) {
    out.push_back(string_value((*value)[i], index(join(path, key), i)));
  }
  return out;
}

std::uint64_t unsigned_value(const Json& value, const std::string& path, std::uint64_t max) {
  if (!value.is_number_unsigned() || value.get<std::uint64_t>() > max) {
    schema(path, "expected a whole number from 0 to " + std::to_string(max));
  }
  return value.get<std::uint64_t>();
}

double positive_number(const Json& object, std::string_view key, const std::string& path) {
  const Json* value = member(object, key);
  if (value == nullptr) {
    return 0;
  }
  if (!value->is_number() || value->get<double>() < 0) {
    schema(join(path, key), "expected a number of at least 0");
  }
  return value->get<double>();
}

std::string required_text(const Json& object, std::string_view key, const std::string& path) {
  auto text = optional_string(object, key, path);
  if (!text || text->empty()) {
    schema(join(path, key), "required, a non-empty string");
  }
  return *text;
}

// "167/5" -> {167, 5}.
LayerPair layer_pair(const Json& value, const std::string& path) {
  const std::string text = string_value(value, path);
  const auto slash = text.find('/');
  LayerPair pair;
  const char* end = text.data() + text.size();
  const bool ok = slash != std::string::npos &&
                  std::from_chars(text.data(), text.data() + slash, pair.layer).ptr == text.data() + slash &&
                  std::from_chars(text.data() + slash + 1, end, pair.datatype).ptr == end && pair.layer >= 0 &&
                  pair.datatype >= 0 && slash > 0 && slash + 1 < text.size();
  if (!ok) {
    schema(path, "expected \"<layer>/<datatype>\"");
  }
  return pair;
}

PdkRule read_pdk(const Json& root) {
  const Json* value = member(root, "pdk");
  if (value == nullptr) {
    schema("pdk", "required, an object with a family");
  }
  const Json& pdk = require_object(*value, "pdk");
  PdkRule rule;
  rule.family = required_text(pdk, "family", "pdk");
  rule.variants = string_list(pdk, "variants", "pdk");
  rule.version_hash = optional_string(pdk, "version_hash", "pdk");
  rule.min_version_hash = optional_string(pdk, "min_version_hash", "pdk");
  return rule;
}

std::vector<Slot> read_slots(const Json& root) {
  std::vector<Slot> slots;
  const Json* value = member(root, "slots");
  if (value == nullptr) {
    return slots;
  }
  if (!value->is_array()) {
    schema("slots", "expected an array");
  }
  for (std::size_t i = 0; i < value->size(); ++i) {
    const std::string path = index("slots", i);
    const Json& object = require_object((*value)[i], path);
    Slot slot;
    slot.name = required_text(object, "name", path);
    slot.width_um = positive_number(object, "width_um", path);
    slot.height_um = positive_number(object, "height_um", path);
    slot.generator = string_or_empty(object, "generator", path);
    // A fixed slot needs its size: a missing or zero size would be a 0 x 0
    // die that every design fails as "shapes outside".
    if (slot.generator.empty() && !(slot.width_um > 0 && slot.height_um > 0)) {
      schema(path, "a slot without a generator needs width_um and height_um above 0");
    }
    slots.push_back(std::move(slot));
  }
  return slots;
}

TopRule read_top(const Json& root) {
  TopRule top;
  const Json* value = member(root, "top");
  if (value == nullptr) {
    return top;
  }
  const Json& object = require_object(*value, "top");
  top.literal = optional_string(object, "literal", "top");
  top.pattern = optional_string(object, "pattern", "top");
  top.equals_file_stem = bool_or(object, "equals_file_stem", "top", false);
  top.from_field = optional_string(object, "from_field", "top");
  const int rules = int{top.literal.has_value()} + int{top.pattern.has_value()} + int{top.from_field.has_value()};
  if (rules > 1) {
    schema("top", "expected one of literal, pattern or from_field");
  }
  return top;
}

LayerRules read_layers(const Json& root) {
  LayerRules layers;
  const Json* value = member(root, "layers");
  if (value == nullptr) {
    return layers;
  }
  const Json& object = require_object(*value, "layers");
  layers.valid = string_list(object, "valid", "layers");
  layers.forbidden = string_list(object, "forbidden", "layers");
  layers.boundary = string_or_empty(object, "boundary", "layers");
  layers.pin_layers = string_list(object, "pin_layers", "layers");
  layers.power_pins = string_list(object, "power_pins", "layers");
  return layers;
}

Requirements read_requires(const Json& root) {
  Requirements req;
  const Json* value = member(root, "requires");
  if (value == nullptr) {
    return req;
  }
  const Json& object = require_object(*value, "requires");
  req.seal_ring = bool_or(object, "seal_ring", "requires", false);
  req.fill = bool_or(object, "fill", "requires", false);
  req.lvs = bool_or(object, "lvs", "requires", false);
  req.origin_zero = bool_or(object, "origin_zero", "requires", false);
  req.dbu_0_001 = bool_or(object, "dbu_0_001", "requires", false);
  req.seal_ring_cell = string_or_empty(object, "seal_ring_cell", "requires");
  req.fill_cell = string_or_empty(object, "fill_cell", "requires");
  return req;
}

// The `-rd` variables of a deck item, in file order (Q-TAPEOUT-61).
std::vector<std::pair<std::string, std::string>> read_variables(const Json& check, const std::string& path) {
  std::vector<std::pair<std::string, std::string>> variables;
  const Json* value = member(check, "variables");
  if (value == nullptr) {
    return variables;
  }
  const std::string vpath = join(path, "variables");
  require_object(*value, vpath);
  for (const auto& [name, text] : value->items()) {
    variables.emplace_back(name, string_value(text, join(vpath, name)));
  }
  return variables;
}

template <typename Enum>
Enum enum_or(const Json& check, std::string_view key, const std::string& path, Enum fallback,
             std::optional<Enum> (*parse)(std::string_view) noexcept, std::string_view expected) {
  const auto text = optional_string(check, key, path);
  if (!text) {
    return fallback;
  }
  const auto parsed = parse(*text);
  if (!parsed) {
    schema(join(path, key), expected);
  }
  return *parsed;
}

ItemSpec check_defaults(const std::string& id) {
  ItemSpec spec;
  spec.id = id;
  if (const auto item = default_item(id)) {
    spec.category = item->category;
    spec.severity = item->severity;
    spec.optional = item->optional;
  } else {
    spec.category = Category::package;
    spec.optional = true;
  }
  return spec;
}

std::optional<DeckSpec> read_deck(const Json& check, const std::string& path) {
  const auto deck_path = optional_string(check, "deck", path);
  auto variables = read_variables(check, path);
  auto informational = string_list(check, "informational", path);
  if (!deck_path && variables.empty() && informational.empty()) {
    return std::nullopt;
  }
  return DeckSpec{deck_path.value_or(std::string{}), std::move(variables), std::move(informational)};
}

// An id Hefesto has no evaluator for would stay `not-run` for ever and,
// blocking by default, keep the run from being ready (a typo such as
// "top_cell" for "top-cell"). Such an id needs `external` or
// `program_name`, the program's own check (Q-TAPEOUT-94).
void check_known_id(const ItemSpec& spec, const std::string& path) {
  const bool known = default_item(spec.id).has_value() || spec.id.starts_with("klayout:");
  if (!known && spec.external.empty() && spec.program_name.empty()) {
    refuse(profile_codes::kSemantic, join(path, "id") + ": unknown check id \"" + spec.id +
                                   "\": not a default item or klayout:<name>, and no external or program_name");
  }
}

ItemSpec read_check(const Json& value, const std::string& path) {
  const Json& check = require_object(value, path);
  ItemSpec spec = check_defaults(required_text(check, "id", path));
  spec.title = string_or_empty(check, "title", path);
  spec.category = enum_or(check, "category", path, spec.category, &parse_category,
                          "expected structure, geometry, drc, electrical, manufacturing or package");
  spec.severity = enum_or(check, "severity", path, spec.severity, &parse_severity,
                          "expected \"blocking\" or \"warning\"");
  spec.program_name = string_or_empty(check, "program_name", path);
  spec.waivable = bool_or(check, "waivable", path, true);
  spec.optional = bool_or(check, "optional", path, spec.optional);
  spec.external = string_or_empty(check, "external", path);
  spec.deck = read_deck(check, path);
  check_known_id(spec, path);
  return with_defaults(std::move(spec));
}

std::vector<ItemSpec> read_checks(const Json& root) {
  std::vector<ItemSpec> checks;
  const Json* value = member(root, "checks");
  if (value == nullptr) {
    return checks;
  }
  if (!value->is_array()) {
    schema("checks", "expected an array");
  }
  for (std::size_t i = 0; i < value->size(); ++i) {
    checks.push_back(read_check((*value)[i], index("checks", i)));
  }
  return checks;
}

std::optional<SealRingSpec> read_seal_ring(const Json& root) {
  const Json* value = member(root, "seal_ring");
  if (value == nullptr) {
    return std::nullopt;
  }
  const Json& object = require_object(*value, "seal_ring");
  SealRingSpec spec;
  if (const Json* marker = member(object, "marker_layer")) {
    spec.marker_layer = layer_pair(*marker, "seal_ring.marker_layer");
  }
  spec.cells = string_list(object, "cells", "seal_ring");
  return spec;
}

std::optional<CellNameRules> read_cell_names(const Json& root) {
  const Json* value = member(root, "cell_names");
  if (value == nullptr) {
    return std::nullopt;
  }
  const Json& object = require_object(*value, "cell_names");
  CellNameRules rules;
  if (const Json* max = member(object, "max_length")) {
    rules.max_length = static_cast<std::uint32_t>(unsigned_value(*max, "cell_names.max_length", 65535));
  }
  rules.prefix = optional_string(object, "prefix", "cell_names");
  return rules;
}

ChecklistProfile read_root(const Json& root) {
  require_object(root, "(document)");
  ChecklistProfile profile;
  profile.id = required_text(root, "id", "");
  const Json* version = member(root, "version");
  if (version == nullptr) {
    schema("version", "required, a whole number");
  }
  profile.version = static_cast<std::uint32_t>(unsigned_value(*version, "version", 0xFFFFFFFFU));
  profile.title = string_or_empty(root, "title", "");
  profile.pdk = read_pdk(root);
  profile.slots = read_slots(root);
  profile.top = read_top(root);
  profile.layers = read_layers(root);
  profile.requirements = read_requires(root);
  profile.checks = read_checks(root);
  if (const Json* grid = member(root, "manufacturing_grid_nm")) {
    profile.manufacturing_grid_nm = static_cast<std::int64_t>(unsigned_value(*grid, "manufacturing_grid_nm", 1000000));
  }
  profile.seal_ring = read_seal_ring(root);
  profile.pin_template = optional_string(root, "pin_template", "");
  profile.cell_names = read_cell_names(root);
  return profile;
}

bool is_reserved(std::string_view name) noexcept {
  return std::find(std::begin(kReservedDeckVariables), std::end(kReservedDeckVariables), name) !=
         std::end(kReservedDeckVariables);
}

void check_deck(const ItemSpec& spec) {
  if (spec.id.starts_with("klayout:") && (!spec.deck || spec.deck->deck_path.empty())) {
    refuse(profile_codes::kSemantic, "check " + spec.id + " is a KLayout deck item without a deck path");
  }
  if (!spec.deck) {
    return;
  }
  for (const auto& [name, value] : spec.deck->variables) {
    if (is_reserved(name)) {
      refuse(profile_codes::kReservedVariable, "check " + spec.id + " sets reserved -rd variable " + name);
    }
    if (!is_valid_variable_name(name)) {
      refuse(profile_codes::kVariable, "check " + spec.id + " has invalid -rd variable name \"" + name + "\"");
    }
    if (!is_valid_variable_value(value)) {
      refuse(profile_codes::kVariable, "check " + spec.id + " -rd variable " + name +
                                           " has a NUL or line break in its value");
    }
  }
}

void check_semantics(const ChecklistProfile& profile) {
  if (profile.id.empty()) {
    schema("id", "required, a non-empty string");
  }
  if (profile.pdk.family.empty()) {
    schema("pdk.family", "required, a non-empty string");
  }
  std::set<std::string_view> ids;
  for (const auto& spec : profile.checks) {
    if (!ids.insert(spec.id).second) {
      refuse(profile_codes::kSemantic, "check id " + spec.id + " appears twice");
    }
    check_deck(spec);
  }
}

}  // namespace

bool is_valid_variable_name(std::string_view name) noexcept {
  const auto alpha = [](char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_'; };
  const auto alnum = [&alpha](char c) { return alpha(c) || (c >= '0' && c <= '9'); };
  return !name.empty() && alpha(name.front()) && std::all_of(name.begin() + 1, name.end(), alnum);
}

bool is_valid_variable_value(std::string_view value) noexcept {
  return value.find_first_of(std::string_view{"\0\r\n", 3}) == std::string_view::npos;
}

diag::Status validate(const ChecklistProfile& profile) {
  try {
    check_semantics(profile);
  } catch (const Refusal& refusal) {
    return diag::make(refusal.code, refusal.text);
  }
  return diag::Done{};
}

diag::Outcome<ChecklistProfile> parse_profile(std::string_view json, const ProfileLimits& limits) {
  if (json.size() > limits.max_bytes) {
    return diag::make(profile_codes::kTooLarge, "checklist profile is " + std::to_string(json.size()) +
                                                    " bytes, over the limit of " + std::to_string(limits.max_bytes));
  }
  // A program profile file (m13-tapeout-shuttle's format) is read by the
  // shuttle reader and mapped (Q-TAPEOUT-27, -65, -320).
  if (is_program_profile_text(json)) {
    return parse_program_profile(json);
  }
  if (detail::json_too_deep(json)) {
    return diag::make(profile_codes::kNotJson, "checklist profile nests deeper than " +
                                                   std::to_string(detail::kMaxJsonDepth) + " levels");
  }
  const Json root = Json::parse(json, nullptr, false);
  if (root.is_discarded()) {
    return diag::make(profile_codes::kNotJson, "checklist profile is not valid JSON");
  }
  try {
    ChecklistProfile profile = read_root(root);
    check_semantics(profile);
    return profile;
  } catch (const Refusal& refusal) {
    return diag::make(refusal.code, refusal.text);
  }
}

diag::Outcome<ChecklistProfile> load_profile(gds::ByteSource& source, const ProfileLimits& limits) {
  auto read = detail::read_capped(source, limits.max_bytes);
  if (!read.ok()) {
    return read.error();
  }
  if (read.value().over_cap) {
    return diag::make(profile_codes::kTooLarge,
                      "checklist profile is over the limit of " + std::to_string(limits.max_bytes) + " bytes");
  }
  return parse_profile(read.value().bytes, limits);
}

}  // namespace hefesto::tapeout::signoff
