// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Cross-probing from and to the schematic (hefesto/schem/sim/crossprobe.hpp).
//
// Added in M9 R7 (SCHEMSIM, tasks 16.2 and 16.3). Owner: SCHEMSIM.

#include "hefesto/schem/sim/crossprobe.hpp"

#include <algorithm>
#include <memory>
#include <utility>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/sim/result/raw.hpp"
#include "schem/sim/text.hpp"

namespace hefesto::schem {

namespace {

constexpr std::string_view kNoCounterpart = "SCHEM-SIM-007";

// `text` without `open` and a final `)`, when it has that form.
std::optional<std::string_view> inside(std::string_view text, std::string_view open) {
  if (text.size() <= open.size() || !text.starts_with(open) || !text.ends_with(')')) return std::nullopt;
  return text.substr(open.size(), text.size() - open.size() - 1);
}

bool same_name(std::string_view a, std::string_view b) {
  return sim_text::lower(a) == sim_text::lower(b);
}

// The vectors whose name, or display name, is one of `names`
// (case-insensitively), in plot order.
std::vector<std::string> vectors_named(const std::vector<sim::Vector>& vectors, const std::vector<std::string>& names) {
  std::vector<std::string> out;
  for (const sim::Vector& v : vectors) {
    const std::string name = sim_text::lower(v.name);
    const std::string display = sim_text::lower(sim::display_name(v));
    if (std::ranges::find(names, name) != names.end() || std::ranges::find(names, display) != names.end()) {
      out.push_back(v.name);
    }
  }
  return out;
}

// The instance of `level` a vector path component names: the name itself or
// `x` followed by it, case-insensitively.
std::optional<std::string> instance_named(const LevelNames& level, std::string_view component) {
  for (const std::string& instance : level.instances) {
    if (instance.empty()) continue;
    if (same_name(instance, component) || same_name("x" + instance, component)) return instance;
  }
  return std::nullopt;
}

std::string level_net(const LevelNames& level, std::string_view net) {
  const auto it = std::ranges::find_if(level.nets, [net](const std::string& n) { return same_name(n, net); });
  return it == level.nets.end() ? sim_text::lower(net) : *it;
}

std::string normal_file(std::string_view file) {
  return platform::Path{std::string{file}}.lexically_normal().generic_string();
}

// The cell of a map entry's section: the side's top cell for top-level
// entries.
std::string entry_cell(std::string_view hier_path, const std::string& top) {
  return hier_path.empty() ? top : std::string{hier_path};
}

// The map section of `cell`: empty for the side's top cell.
std::string section_of(const std::string& cell, const std::string& top) {
  return cell == top ? std::string{} : cell;
}

int other(int circuit) {
  return circuit == 1 ? 2 : 1;
}

const netlist::NetEntry* schematic_net(const netlist::NameMap& map, const SchematicObject& object) {
  const std::string file = normal_file(object.schematic);
  for (const netlist::NetEntry& entry : map.nets) {
    const netlist::SchematicRef* wire = entry.wire();
    if (wire != nullptr && normal_file(wire->schematic) == file && entry.layout_name == object.net) return &entry;
  }
  return nullptr;
}

const netlist::DeviceEntry* schematic_device(const netlist::NameMap& map, const SchematicObject& object) {
  const std::string file = normal_file(object.schematic);
  for (const netlist::DeviceEntry& entry : map.devices) {
    const netlist::SchematicRef* instance = entry.instance();
    if (instance != nullptr && normal_file(instance->schematic) == file && instance->object == object.object) {
      return &entry;
    }
  }
  return nullptr;
}

diag::Diagnostic no_counterpart(std::string_view side) {
  return diag::make(kNoCounterpart, "no " + std::string{side} + " counterpart");
}

// The netlist name and cell of a selected schematic object, as circuit
// `sides.schematic_circuit` names it.
std::optional<LvsPartner> schematic_name(const LvsSides& sides, const SchematicObject& object,
                                         lvs::ObjectRef::Kind& kind) {
  if (object.object.kind == ObjectKind::instance) {
    if (const netlist::DeviceEntry* device = schematic_device(*sides.schematic, object)) {
      kind = lvs::ObjectRef::Kind::device;
      return LvsPartner{entry_cell(device->hier_path, sides.schematic_top), device->netlist_name};
    }
    if (object.net.empty()) return std::nullopt;  // an instance that is no label or port
  }
  kind = lvs::ObjectRef::Kind::net;
  const netlist::NetEntry* net = schematic_net(*sides.schematic, object);
  if (net == nullptr) return std::nullopt;
  return LvsPartner{entry_cell(net->hier_path, sides.schematic_top), net->netlist_name};
}

std::vector<netlist::LayoutPoint> layout_places(const LvsSides& sides, lvs::ObjectRef::Kind kind,
                                                const LvsPartner& partner) {
  const std::string section = section_of(partner.cell, sides.layout_top);
  std::vector<netlist::LayoutPoint> places;
  if (kind == lvs::ObjectRef::Kind::device) {
    const netlist::DeviceEntry* device = sides.layout->find_device(partner.name, section);
    if (device != nullptr && device->location() != nullptr) places.push_back(*device->location());
    return places;
  }
  const netlist::NetEntry* net = sides.layout->find_net(partner.name, section);
  if (net != nullptr && net->layout() != nullptr) places.push_back(*net->layout());
  return places;
}

// The partner of pin `name` of `cell` (circuit `circuit`) in one pair: its
// pins are aligned (circuit 2's in circuit 1's order); an unmatched pin
// (`(no matching pin)` or empty) has none.
std::optional<LvsPartner> pin_partner(const lvs::PairReport& report, int circuit, std::string_view cell,
                                      std::string_view name) {
  if (!report.pins || (circuit == 1 ? report.cell1 : report.cell2) != cell) return std::nullopt;
  const auto& from = circuit == 1 ? report.pins->first : report.pins->second;
  const auto& to = circuit == 1 ? report.pins->second : report.pins->first;
  const auto it = std::ranges::find(from, name);
  if (it == from.end()) return std::nullopt;
  const auto i = static_cast<std::size_t>(it - from.begin());
  if (i >= to.size() || to[i].empty() || to[i].front() == '(') return std::nullopt;
  return LvsPartner{circuit == 1 ? report.cell2 : report.cell1, to[i]};
}

}  // namespace

std::vector<std::string> schematic_net_vectors(const std::vector<sim::Vector>& vectors, std::string_view name) {
  const std::string lower = sim_text::lower(name);
  return vectors_named(vectors, {"v(" + lower + ")", lower});
}

std::vector<std::string> device_current_vectors(const std::vector<sim::Vector>& vectors, std::string_view device) {
  const std::string d = sim_text::lower(device);
  const std::size_t dot = d.rfind('.');
  const std::string letter = d.substr(dot == std::string::npos ? 0 : dot + 1, 1);
  const std::string flat = letter + "." + d;
  std::vector<std::string> out;
  for (const std::string& name : {"i(" + d + ")", d + "#branch", "@" + d + "[id]", "@" + d + "[i]",
                                  "@" + flat + "[id]", "@" + flat + "[i]", flat + "#branch"}) {
    for (std::string& found : vectors_named(vectors, {name})) {
      if (std::ranges::find(out, found) == out.end()) out.push_back(std::move(found));
    }
  }
  return out;
}

std::optional<VectorNet> vector_net(std::string_view vector, const LevelNamesAt& levels) {
  std::string_view name = sim_text::trim(vector);
  if (auto node = inside(name, "v(")) name = *node;
  if (auto node = inside(name, "V(")) name = *node;
  if (name.empty() || name.starts_with("i(") || name.starts_with("I(") || name.starts_with('@') ||
      sim_text::lower(name).ends_with("#branch")) {
    return std::nullopt;
  }
  const std::vector<std::string_view> components = sim_text::split(name, '.');
  VectorNet out;
  for (std::size_t i = 0; i + 1 < components.size(); ++i) {
    const auto level = levels(out.path);
    if (!level) return std::nullopt;
    const auto instance = instance_named(*level, components[i]);
    if (!instance) return std::nullopt;
    out.path.elements.push_back(*instance);
  }
  const auto level = levels(out.path);
  if (!level) return std::nullopt;
  out.net = level_net(*level, components.back());
  return out;
}

LvsPartnerLookup pin_partners(const lvs::LvsResult& result) {
  auto reports = std::make_shared<const std::vector<lvs::PairReport>>(result.reports);
  return [reports](int circuit, lvs::ObjectRef::Kind kind, std::string_view cell,
                   std::string_view name) -> std::optional<LvsPartner> {
    if (kind != lvs::ObjectRef::Kind::net && kind != lvs::ObjectRef::Kind::pin) return std::nullopt;
    for (const lvs::PairReport& report : *reports) {
      if (auto found = pin_partner(report, circuit, cell, name)) return found;
    }
    return std::nullopt;
  };
}

diag::Outcome<std::vector<netlist::LayoutPoint>> schematic_to_layout(const LvsSides& sides,
                                                                     const LvsPartnerLookup& partner,
                                                                     const SchematicObject& object) {
  if (sides.schematic == nullptr || sides.layout == nullptr || !partner) return no_counterpart("layout");
  lvs::ObjectRef::Kind kind = lvs::ObjectRef::Kind::net;
  const auto name = schematic_name(sides, object, kind);
  if (!name) return no_counterpart("layout");
  const auto found = partner(sides.schematic_circuit, kind, name->cell, name->name);
  if (!found) return no_counterpart("layout");
  std::vector<netlist::LayoutPoint> places = layout_places(sides, kind, *found);
  if (places.empty()) return no_counterpart("layout");
  return places;
}

diag::Outcome<netlist::SchematicRef> layout_to_schematic(const LvsSides& sides, const LvsPartnerLookup& partner,
                                                         const LayoutObject& object) {
  if (sides.schematic == nullptr || !partner) return no_counterpart("schematic");
  const auto found = partner(other(sides.schematic_circuit), object.kind, object.cell, object.name);
  if (!found) return no_counterpart("schematic");
  const std::string section = section_of(found->cell, sides.schematic_top);
  if (object.kind == lvs::ObjectRef::Kind::device) {
    const netlist::DeviceEntry* device = sides.schematic->find_device(found->name, section);
    if (device == nullptr || device->instance() == nullptr) return no_counterpart("schematic");
    return *device->instance();
  }
  const netlist::NetEntry* net = sides.schematic->find_net(found->name, section);
  if (net == nullptr || net->wire() == nullptr) return no_counterpart("schematic");
  return *net->wire();
}

}  // namespace hefesto::schem
