// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The mapping of a program profile (m13-tapeout-shuttle's model, read-only)
// to the checklist profile (see hefesto/tapeout/signoff/profile/program.hpp;
// design D4, Q-TAPEOUT-27, -65, -320).
//
// Owner: MODEL (round 3).

#include "hefesto/tapeout/signoff/profile/program.hpp"

#include <algorithm>
#include <array>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/tapeout/shuttle/profile/reader.hpp"
#include "hefesto/tapeout/shuttle/profile/sources/source.hpp"
#include "hefesto/tapeout/signoff/run/order.hpp"
#include "tapeout/signoff/model/codes.hpp"

namespace hefesto::tapeout::signoff {

namespace {

using Json = nlohmann::ordered_json;

struct IdPair {
  std::string_view program;
  std::string_view checklist;
};

// Program check ids of the shuttle profiles (assets/tapeout/shuttle/
// profiles) that name a checklist item.
constexpr std::array<IdPair, 16> kCheckIds = {{
    {"topcell-check", "top-cell"},
    {"check-top-level", "top-cell"},
    {"boundary-check", "boundary"},
    {"check-size", "boundary"},
    {"cell-name-check", "cell-names"},
    {"illegal-cellname-check", "cell-names"},
    {"layer-check", "layers"},
    {"zero-area-polygons", "zero-area"},
    {"seal-ring-present", "seal-ring"},
    {"fillers-included", "fill"},
    {"density", "density"},
    {"pin-check", "pins"},
    {"power-pin-check", "power-pins"},
    {"magic-drc", "magic-drc"},
    {"antenna", "antenna"},
    {"lvs", "lvs"},
}};

std::string layer_text(const shuttle::LayerRef& ref) {
  if (ref.layer && ref.datatype) {
    return std::to_string(*ref.layer) + "/" + std::to_string(*ref.datatype);
  }
  return ref.name;
}

std::vector<std::string> layer_texts(const std::vector<shuttle::LayerRef>& refs, bool prefer_name) {
  std::vector<std::string> out;
  for (const auto& ref : refs) {
    out.push_back(prefer_name && !ref.name.empty() ? ref.name : layer_text(ref));
  }
  return out;
}

LayerRules map_layers(const shuttle::LayerRules& in) {
  LayerRules out;
  out.valid = layer_texts(in.valid, false);
  out.forbidden = layer_texts(in.forbidden, false);
  out.boundary = in.boundary;
  out.pin_layers = layer_texts(in.pin_layers, true);
  for (const auto& pin : in.power_pins) {
    if (!pin.optional) {
      out.power_pins.push_back(pin.name);
    }
  }
  return out;
}

TopRule map_top(const shuttle::TopRule& in) {
  TopRule out;
  out.equals_file_stem = in.equals_file_stem;
  switch (in.kind) {
    case shuttle::TopRule::Kind::literal:
      if (!in.literals.empty()) {
        out.literal = in.literals.front();
      }
      break;
    case shuttle::TopRule::Kind::pattern:
      out.pattern = in.pattern;
      break;
    case shuttle::TopRule::Kind::from_field:
      out.from_field = in.from_field;
      break;
  }
  return out;
}

Requirements map_requires(const shuttle::Requires& in) {
  Requirements out;
  out.seal_ring = in.seal_ring;
  out.fill = in.fill;
  out.lvs = in.lvs;
  out.origin_zero = in.origin_zero;
  out.dbu_0_001 = in.dbu_0_001;
  out.seal_ring_cell = in.seal_ring_cell.empty() ? std::string{} : in.seal_ring_cell.front();
  out.fill_cell = in.fill_cell.empty() ? std::string{} : in.fill_cell.front();
  return out;
}

std::vector<Slot> map_slots(const std::vector<shuttle::Slot>& in) {
  std::vector<Slot> out;
  for (const auto& slot : in) {
    out.push_back(Slot{slot.name, slot.width_um.value_or(0.0), slot.height_um.value_or(0.0),
                       slot.generator.value_or(std::string{})});
  }
  return out;
}

// The value of the unknown member at `pointer`, or a discarded value.
Json extra_value(const shuttle::ProgramProfile& program, std::string_view pointer) {
  for (const auto& member : program.extra) {
    if (member.path == pointer) {
      return Json::parse(member.json, nullptr, false);
    }
  }
  return Json(Json::value_t::discarded);
}

// A check's optional checklist fields kept as unknown members.
void apply_check_extras(const shuttle::ProgramProfile& program, std::size_t index, ItemSpec& spec) {
  const std::string at = "/checks/" + std::to_string(index) + "/";
  if (const Json title = extra_value(program, at + "title"); title.is_string()) {
    spec.title = title.get<std::string>();
  }
  if (const Json category = extra_value(program, at + "category"); category.is_string()) {
    spec.category = parse_category(category.get<std::string>()).value_or(spec.category);
  }
  if (const Json optional = extra_value(program, at + "optional"); optional.is_boolean()) {
    spec.optional = optional.get<bool>();
  }
  const Json informational = extra_value(program, at + "informational");
  if (spec.deck && informational.is_array()) {
    for (const auto& category : informational) {
      if (category.is_string()) {
        spec.deck->informational.push_back(category.get<std::string>());
      }
    }
  }
}

ItemSpec map_check(const shuttle::CheckItem& check) {
  ItemSpec spec;
  spec.id = check.klayout ? "klayout:" + check.id : checklist_item_id(check.id);
  if (const auto item = default_item(spec.id)) {
    spec.category = item->category;
    spec.optional = item->optional;
  } else {
    spec.category = Category::package;
    spec.optional = true;
  }
  spec.severity = check.severity == shuttle::CheckSeverity::error ? Severity::blocking : Severity::warning;
  spec.program_name = check.program_name;
  spec.waivable = check.waivable;
  spec.external = check.external.value_or(std::string{});
  if (check.klayout) {
    DeckSpec deck;
    deck.deck_path = check.klayout->deck;
    for (const auto& variable : check.klayout->variables) {
      deck.variables.emplace_back(variable.name, variable.value);
    }
    spec.deck = std::move(deck);
  }
  return spec;
}

bool listed(const std::vector<ItemSpec>& checks, std::string_view id) {
  return std::any_of(checks.begin(), checks.end(), [id](const ItemSpec& s) { return s.id == id; });
}

std::vector<ItemSpec> map_checks(const shuttle::ProgramProfile& program) {
  std::vector<ItemSpec> out;
  for (std::size_t i = 0; i < program.checks.size(); ++i) {
    ItemSpec spec = map_check(program.checks[i]);
    if (listed(out, spec.id)) {
      continue;  // a second program check for the same item
    }
    apply_check_extras(program, i, spec);
    out.push_back(std::move(spec));
  }
  const std::array<std::pair<std::string_view, bool>, 3> required = {{
      {"seal-ring", program.requirements.seal_ring},
      {"fill", program.requirements.fill},
      {"lvs", program.requirements.lvs},
  }};
  for (const auto& [id, needed] : required) {
    if (needed && !listed(out, id)) {
      ItemSpec spec = map_check(shuttle::CheckItem{std::string{id}, {}, shuttle::CheckSeverity::error, false, {}, {}, {}});
      spec.program_name.clear();
      out.push_back(std::move(spec));
    }
  }
  return out;
}

// The root-level optional checklist fields, validated by the checklist's
// own reader (a document with only those fields).
diag::Status apply_root_extras(const shuttle::ProgramProfile& program, ChecklistProfile& out) {
  Json doc = Json::object();
  doc["id"] = program.id;
  doc["version"] = program.version;
  doc["pdk"] = Json{{"family", program.pdk.family}};
  for (const char* key : {"manufacturing_grid_nm", "seal_ring", "pin_template", "cell_names"}) {
    if (Json value = extra_value(program, std::string{"/"} + key); !value.is_discarded()) {
      doc[key] = std::move(value);
    }
  }
  auto parsed = parse_profile(doc.dump());
  if (!parsed.ok()) {
    return parsed.error();
  }
  out.manufacturing_grid_nm = parsed.value().manufacturing_grid_nm;
  out.seal_ring = parsed.value().seal_ring;
  out.pin_template = parsed.value().pin_template;
  out.cell_names = parsed.value().cell_names;
  return diag::Done{};
}

}  // namespace

std::string checklist_item_id(std::string_view program_check_id) {
  for (const auto& pair : kCheckIds) {
    if (pair.program == program_check_id) {
      return std::string{pair.checklist};
    }
  }
  return std::string{program_check_id};
}

diag::Outcome<ChecklistProfile> from_program_profile(const shuttle::ProgramProfile& program) {
  ChecklistProfile out;
  out.id = program.id;
  out.version = program.version;
  out.title = program.title;
  out.pdk = PdkRule{program.pdk.family, program.pdk.variants, program.pdk.required_version,
                    program.pdk.minimum_version};
  out.slots = map_slots(program.slots);
  out.top = map_top(program.top);
  out.layers = map_layers(program.layers);
  out.requirements = map_requires(program.requirements);
  out.checks = map_checks(program);
  if (auto extras = apply_root_extras(program, out); !extras.ok()) {
    return extras.error();
  }
  if (auto valid = validate(out); !valid.ok()) {
    return valid.error();
  }
  return out;
}

diag::Outcome<ChecklistProfile> parse_program_profile(std::string_view json) {
  auto program = shuttle::read_profile(json);
  if (!program.ok()) {
    return diag::make(profile_codes::kSchema, "program profile: " + program.error().code + ": " + program.error().text);
  }
  return from_program_profile(program.value());
}

namespace {

// A check written in the checklist's own format: a `deck` path or an object
// of `-rd` variables, or the checklist's `blocking` severity.
bool checklist_check(const Json& check) {
  if (!check.is_object()) {
    return false;
  }
  const auto severity = check.find("severity");
  return check.contains("deck") || (check.contains("variables") && check["variables"].is_object()) ||
         (severity != check.end() && *severity == "blocking");
}

}  // namespace

bool is_program_profile_text(std::string_view json) {
  const Json root = Json::parse(json, nullptr, false);
  if (!root.is_object() || !root.contains("package")) {
    return false;
  }
  const auto checks = root.find("checks");
  return checks == root.end() || !checks->is_array() || std::none_of(checks->begin(), checks->end(), checklist_check);
}

std::optional<diag::Outcome<ProgramProfileText>> find_builtin_program_profile(std::string_view id_or_alias) {
  for (const auto& asset : shuttle::embedded_profiles()) {
    auto program = shuttle::read_profile(asset.json);
    if (!program.ok()) {
      continue;
    }
    const auto& aliases = program.value().aliases;
    if (program.value().id != id_or_alias &&
        std::find(aliases.begin(), aliases.end(), id_or_alias) == aliases.end()) {
      continue;
    }
    auto mapped = from_program_profile(program.value());
    if (!mapped.ok()) {
      return diag::Outcome<ProgramProfileText>{mapped.error()};
    }
    return diag::Outcome<ProgramProfileText>{ProgramProfileText{std::move(mapped).value(), std::string{asset.json}}};
  }
  return std::nullopt;
}

std::vector<std::string> builtin_program_profile_ids() {
  std::vector<std::string> ids;
  for (const auto& asset : shuttle::embedded_profiles()) {
    if (auto program = shuttle::read_profile(asset.json); program.ok()) {
      ids.push_back(program.value().id);
    }
  }
  std::sort(ids.begin(), ids.end());
  return ids;
}

}  // namespace hefesto::tapeout::signoff
