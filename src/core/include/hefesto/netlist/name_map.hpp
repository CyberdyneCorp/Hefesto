// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// netlist::NameMap: what each name of a rendered netlist stands for in the
// layout or the schematic it came from (Q-LVS-33 (a), approved 2026-11-22;
// openspec/changes/m9-lvs-simulation design.md D4, D16, "Area contracts"
// MAPS). One value type shared by netlist::spice::render_with_map (a layout
// netlist) and schem::NetlistResult::names (a schematic netlist); LVS and
// simulation read it and never recompute netlist names.
//
// - `nets`: one entry per net the netlist names, with the netlister's name
//   (after `global` merges, case-collision renames and generated
//   `<cell>_<x>_<y>#` names), the layout name the extractor gave the node,
//   the subcircuit that names it, and either a layout point inside the node
//   or the schematic wire that carries it.
// - `devices`: one entry per device or subcircuit instance line, with its
//   use path and either its layout location or its schematic instance.
//
// Both vectors are sorted by (hier_path, netlist_name) for deterministic
// iteration; a second sorted index orders the nets by layout_name. Build a
// map with NameMap::make (or fill the vectors and call sort()).
// - `resistors` (added in M9 R7, SIMLAYOUT): one entry per explicit
//   resistor of a `.res.ext` overlay the netlist writes (`extresist on`),
//   in write order, with its two nodes' netlist names. The netlist text
//   carries no width for them (as Magic's); simulation takes the segment
//   geometry from the layout (simulation-ui-and-crossprobe "Data feed to 3D
//   overlays").
//
// Owner: MAPS.

#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/schem/edit/edit_state.hpp"

namespace hefesto::netlist {

/// A point in the layout: the use path from the rendered cell (root side
/// first; empty for the rendered cell itself), the point in the coordinates
/// of the innermost cell of that path, and the tile type there (the `.ext`
/// node or device record's type; empty when unknown). For a net the point
/// lies inside the node on that type's plane.
struct LayoutPoint {
  std::vector<std::string> use_path;
  db::Point point;
  std::string type;

  friend bool operator==(const LayoutPoint&, const LayoutPoint&) = default;
};

/// A schematic object: the schematic file of the level that holds it (as
/// the netlister resolved it) and the object (a wire for a net, an instance
/// for a device) in that document's lists.
struct SchematicRef {
  std::string schematic;
  schem::ObjectRef object;

  friend bool operator==(const SchematicRef&, const SchematicRef&) = default;
};

/// Where an entry comes from: nothing known, a layout point, or a schematic
/// object.
using Origin = std::variant<std::monostate, LayoutPoint, SchematicRef>;

struct NetEntry {
  /// The name as written in the netlist.
  std::string netlist_name;
  /// The node's name in the source (the extractor's node name for a
  /// layout, the schematic net name for a schematic).
  std::string layout_name;
  /// The subcircuit whose section writes the name; empty for the top level
  /// (and for every entry of a flat netlist, whose names carry the path).
  std::string hier_path;
  Origin origin;

  [[nodiscard]] const LayoutPoint* layout() const noexcept { return std::get_if<LayoutPoint>(&origin); }
  [[nodiscard]] const SchematicRef* wire() const noexcept { return std::get_if<SchematicRef>(&origin); }

  friend bool operator==(const NetEntry&, const NetEntry&) = default;
};

struct DeviceEntry {
  /// The device or instance name as written in the netlist (`M0`, `X1`).
  std::string netlist_name;
  /// The use path of the cell the device sits in, from the rendered cell
  /// (root side first; empty at the top).
  std::vector<std::string> use_path;
  /// As NetEntry::hier_path.
  std::string hier_path;
  Origin origin;

  [[nodiscard]] const LayoutPoint* location() const noexcept { return std::get_if<LayoutPoint>(&origin); }
  [[nodiscard]] const SchematicRef* instance() const noexcept { return std::get_if<SchematicRef>(&origin); }

  friend bool operator==(const DeviceEntry&, const DeviceEntry&) = default;
};

/// Added in M9 R7 (SIMLAYOUT): an explicit resistor of a `.res.ext`
/// overlay as the netlist writes it (`R<n> <node1> <node2> <value>`).
struct ResistorEntry {
  std::string netlist_name;  // `R3`
  std::string hier_path;     // as NetEntry::hier_path
  std::string node1;         // the nodes' netlist names, in card order
  std::string node2;

  friend bool operator==(const ResistorEntry&, const ResistorEntry&) = default;
};

struct NameMap {
  std::vector<NetEntry> nets;        // sorted by (hier_path, netlist_name)
  std::vector<DeviceEntry> devices;  // sorted by (hier_path, netlist_name)
  /// Added in M9 R7: the overlay resistors, in write order (never sorted).
  std::vector<ResistorEntry> resistors;
  /// Indices into `nets`, sorted by (layout_name, hier_path, netlist_name).
  std::vector<std::size_t> by_layout_name;

  /// A map of `nets` and `devices`, sorted and indexed.
  [[nodiscard]] static NameMap make(std::vector<NetEntry> nets, std::vector<DeviceEntry> devices);

  /// Sorts both vectors (stable: equal keys keep their order) and rebuilds
  /// the layout_name index.
  void sort();

  [[nodiscard]] bool empty() const noexcept { return nets.empty() && devices.empty(); }

  /// The net named `netlist_name` in the section `hier_path` (empty: the
  /// top level); nullptr when there is none. Names compare exactly.
  [[nodiscard]] const NetEntry* find_net(std::string_view netlist_name, std::string_view hier_path = {}) const;
  /// The first net (in index order) whose layout_name is `name`; nullptr
  /// when there is none.
  [[nodiscard]] const NetEntry* find_layout_name(std::string_view name) const;
  /// Every net whose layout_name is `name`, in index order.
  [[nodiscard]] std::vector<const NetEntry*> find_layout_names(std::string_view name) const;
  /// The device named `netlist_name` in the section `hier_path`; nullptr
  /// when there is none.
  [[nodiscard]] const DeviceEntry* find_device(std::string_view netlist_name, std::string_view hier_path = {}) const;

  friend bool operator==(const NameMap&, const NameMap&) = default;
};

}  // namespace hefesto::netlist
