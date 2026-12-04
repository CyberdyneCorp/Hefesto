// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// sim::NetNameMap: the simulation net-name map of a layout DUT
// (openspec/changes/m9-lvs-simulation design.md D4 "Two namings, one node",
// D13; Q-SIM-24, approved 2026-11-22; capability
// simulation-netlist-preparation "Net name map").
//
// One entry per SPICE node of the DUT netlist with four fields: the
// `layoutName` computed by the hierarchical naming rule at the entry's
// point, the netlist's `spiceName`, the ngspice `simName`, and the point.
// The netlister's name and the hierarchical node name can differ (a
// case-collision rename, a transistor-terminal name); they are reconciled by
// connectivity, never by comparing strings: SIMDECK fills `layout_name` by
// calling sim::node_name at `point`, and a probe that finds no entry by
// `layout_name` takes the entry whose point lies on the selected node
// (sim::resolve_probe).
//
// The map is immutable once built, ordered by `spice_name` for deterministic
// iteration, with a second sorted index over `layout_name`.
//
// Added in M9 R7 (SIMLAYOUT): the map also carries the segment geometry of
// the DUT subcircuit's `extresist` resistors (ResistorSegment, by card
// name), which the deck text does not give (ext2spice writes no `w=` on
// them, as Magic). sim::read_resistor_edges takes a resistor's width and
// thickness from it when the card has no `w=`.
//
// Owner: SIMPROBE (SIMDECK builds the map).

#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/db/geometry.hpp"

namespace hefesto::sim {

/// A point on a node: the use path from the DUT cell and a point in the
/// coordinates of the innermost cell.
struct LayoutPoint {
  std::vector<std::string> use_path;
  db::Point point;

  friend bool operator==(const LayoutPoint&, const LayoutPoint&) = default;
};

struct NetNameEntry {
  std::string layout_name;  // `layoutName` (simulation-ui-and-crossprobe "Hierarchical node names")
  std::string spice_name;   // `spiceName`, as written in the netlist
  std::string sim_name;     // `simName`, e.g. "xdut.xinv_0.mid"
  LayoutPoint point;        // `point`, from the netlister's name map
  /// The rnode name of an `extresist` network node in mode `rc` (the entry
  /// then carries the parent net's `layout_name`); empty for a net.
  std::string rnode;
};

/// Added in M9 R7 (SIMLAYOUT): the segment of an `extresist` resistor of
/// the DUT subcircuit (card `name`, as the deck writes it): its width across
/// the conductor and that layer's thickness, in µm; nullopt when unknown.
struct ResistorSegment {
  std::string name;
  std::optional<double> width_um;
  std::optional<double> thickness_um;

  friend bool operator==(const ResistorSegment&, const ResistorSegment&) = default;
};

class NetNameMap {
 public:
  NetNameMap() = default;
  explicit NetNameMap(std::vector<NetNameEntry> entries, std::vector<ResistorSegment> segments = {});

  /// The entries sorted by (spice_name, rnode).
  [[nodiscard]] std::span<const NetNameEntry> entries() const noexcept { return entries_; }
  [[nodiscard]] bool empty() const noexcept { return entries_.empty(); }

  /// The net entry (empty rnode first) whose layout_name is `name`; nullptr
  /// when there is none.
  [[nodiscard]] const NetNameEntry* find_layout_name(std::string_view name) const;
  /// The net entry (empty rnode first) whose spice_name is `name`; nullptr
  /// when there is none.
  [[nodiscard]] const NetNameEntry* find_spice_name(std::string_view name) const;
  /// Added in the M9 R5 fix pass (review of PR #155): the entry of node
  /// `name` of the DUT subcircuit itself (net or rnode), never one of an
  /// instance below it, whose spice names repeat: its sim_name is
  /// `xdut.<lower-case name>`, or, for a DUT port, a global or ground, a
  /// name outside `xdut.`. nullptr when the DUT has no such node in the map.
  [[nodiscard]] const NetNameEntry* find_dut_node(std::string_view name) const;
  /// Added in M9 R7: the segment of the DUT resistor card `name` (exact
  /// name); nullptr when the map has none.
  [[nodiscard]] const ResistorSegment* find_segment(std::string_view name) const;
  /// The segments, sorted by name.
  [[nodiscard]] std::span<const ResistorSegment> segments() const noexcept { return segments_; }

 private:
  std::vector<NetNameEntry> entries_;
  std::vector<ResistorSegment> segments_;  // sorted by name
  std::vector<std::size_t> by_layout_name_;  // indices into entries_, sorted by (layout_name, rnode)
  std::vector<std::size_t> dut_nodes_;       // indices of the DUT's own entries, in entries_ order
};

}  // namespace hefesto::sim
