// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The structured views shared by the read tools and the `hefesto://`
// resources (design D11): technology summary, layers, rule table, cell list
// and cell information.
// Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server design D3).

#include <algorithm>
#include <string>
#include <variant>
#include <vector>

#include "hefesto/db/cell.hpp"
#include "hefesto/drc/types.hpp"
#include "hefesto/editor/coordinate_units.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mcp/tools/catalogue/support.hpp"
#include "hefesto/mcp/tools/read/read_tools.hpp"
#include "hefesto/mcp/tools/read/rule_table.hpp"
#include "hefesto/tech/technology.hpp"
#include "hefesto/util/record_order.hpp"

namespace hefesto::mcp::read {

namespace {

Json planes_json(const tech::Technology& t) {
  Json planes = Json::array();
  for (auto p = static_cast<tech::PlaneId>(tech::kFirstUserPlane); p < t.plane_count(); ++p) {
    planes.push_back(std::string{t.plane_name(p)});
  }
  return planes;
}

Json contacts_json(const tech::Technology& t) {
  Json contacts = Json::array();
  for (const tech::ContactInfo& c : t.contacts()) {
    if (c.stacked) {
      continue;
    }
    Json residues = Json::array();
    for (auto r = static_cast<tech::TileType>(tech::kFirstUserType); r < t.user_type_end(); ++r) {
      if (c.residues.test(r)) {
        residues.push_back(std::string{t.type_name(r)});
      }
    }
    contacts.push_back(Json{{"name", std::string{t.type_name(c.type)}}, {"residues", std::move(residues)}});
  }
  return contacts;
}

/// A property value as text: a string as it is, a list of numbers as its
/// numbers separated by spaces, a plane value as `plane`.
std::string value_text(const db::PropertyValue& value) {
  if (const auto* s = std::get_if<std::string>(&value)) {
    return *s;
  }
  const auto join = [](const auto& values) {
    std::string out;
    for (const auto v : values) {
      out += (out.empty() ? "" : " ") + std::to_string(v);
    }
    return out;
  };
  if (const auto* list = std::get_if<db::IntegerList>(&value)) {
    return join(list->values);
  }
  if (const auto* dims = std::get_if<db::DimensionList>(&value)) {
    return join(dims->values);
  }
  if (const auto* doubles = std::get_if<db::DoubleList>(&value)) {
    return join(doubles->values);
  }
  return "plane";
}

Json ports_json(const db::CellDef& def, const tech::Technology& t, const cmd::CoordinateUnits& units) {
  Json ports = Json::array();
  for (const db::Label& l : def.labels()) {
    if (!l.is_port()) {
      continue;
    }
    ports.push_back(Json{{"name", l.text},
                         {"index", l.port_index},
                         {"layer", std::string{t.type_name(l.type)}},
                         {"rect", support::rect_json(l.rect, units)}});
  }
  return ports;
}

}  // namespace

Json tech_summary(const editor::EditorState& editor) {
  if (!editor.technology) {
    return Json::object();
  }
  const tech::Technology& t = *editor.technology;
  const cmd::CoordinateUnits units = editor::coordinate_units(editor);
  Json summary{{"name", t.name()},
               {"version", t.version().version_lines},
               {"description", t.version().description_lines},
               {"format", t.format_version()},
               {"grid", Json{{"internal_per", units.internal_per}, {"lambda_per", units.lambda_per}}},
               {"internal_unit_um", support::um(1, units)},
               {"planes", planes_json(t)},
               {"contacts", contacts_json(t)}};
  if (editor.drc.rules) {
    summary["drc_style"] = editor.drc.rules->style_name();
  }
  return summary;
}

Json layers_json(const editor::EditorState& editor) {
  Json layers = Json::array();
  if (!editor.technology) {
    return layers;
  }
  const tech::Technology& t = *editor.technology;
  for (auto type = static_cast<tech::TileType>(tech::kFirstUserType); type < t.user_type_end(); ++type) {
    const auto plane = t.home_plane(type);
    layers.push_back(Json{{"name", std::string{t.type_name(type)}},
                          {"aliases", t.type_names(type, true)},
                          {"plane", plane ? std::string{t.plane_name(*plane)} : std::string{}},
                          {"contact", t.is_contact(type)}});
  }
  return layers;
}

Json rules_json(const editor::EditorState& editor, std::span<const tech::TileType> layers) {
  if (!editor.technology || !editor.drc.rules) {
    return nullptr;
  }
  const cmd::CoordinateUnits units = editor::coordinate_units(editor);
  const RuleTable table = compile_rule_table(*editor.drc.rules, *editor.technology, layers);
  Json rows = Json::array();
  for (const RuleRow& row : table.rows) {
    const bool area = row.kind == "area";
    const auto value = exact_microns(row.value_iu, units, area);
    const char* unit = value ? (area ? "um2" : "um") : (area ? "i2" : "i");
    rows.push_back(Json{{"kind", row.kind},
                        {"layer", row.layer},
                        {"other", row.other},
                        {"value", value ? *value : std::to_string(row.value_iu)},
                        {"unit", unit},
                        {"value_iu", row.value_iu},
                        {"why", row.why}});
  }
  return Json{{"style", table.style}, {"rules", std::move(rows)}};
}

std::vector<std::string> cell_names(const editor::EditorState& editor) {
  std::vector<std::string> names;
  editor.cells.for_each([&](db::CellDef& def) {
    if (!def.flags().internal) {
      names.push_back(def.name());
    }
  });
  // `cellname list allcells` sorts by natural name order (strcmpbynum).
  std::sort(names.begin(), names.end(),
            [](const std::string& a, const std::string& b) { return util::compare_natural(a, b) < 0; });
  return names;
}

std::vector<std::string> children_of(const db::CellDef& def) {
  std::vector<std::string> names;
  for (const auto& use : def.uses()) {
    if (use->def != nullptr && std::ranges::find(names, use->def->name()) == names.end()) {
      names.push_back(use->def->name());
    }
  }
  return names;
}

Json cell_json(const editor::EditorState& editor, const db::CellDef& def, const cmd::CoordinateUnits& units) {
  Json properties = Json::array();
  def.properties().for_each([&](std::string_view name, const db::PropertyValue& value) {
    properties.push_back(Json{{"name", std::string{name}}, {"value", value_text(value)}});
  });
  Json info{{"cell", def.name()},
            {"bbox", support::rect_json(def.bbox(), units)},
            {"children", children_of(def)},
            {"labels", def.labels().size()},
            {"properties", std::move(properties)},
            {"modified", def.flags().modified}};
  info["ports"] = editor.technology ? ports_json(def, *editor.technology, units) : Json::array();
  return info;
}

}  // namespace hefesto::mcp::read
