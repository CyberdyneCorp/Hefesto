// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Layout node naming and probes (openspec/changes/m9-lvs-simulation
// design.md D4, D13, "Area contracts" SIMPROBE; Q-SIM-24, approved
// 2026-11-22; capability simulation-ui-and-crossprobe "Hierarchical node
// names", "Node name preference order", "Probing a layout net", "Probe names
// without length limits"; the naming rules came from irsim-interface, removed
// from scope on 2026-12-03, Q-LEGACY-152).
//
// node_name implements the naming rule with no length limit in either
// magic-compat mode; the `getnode` command is not implemented (it answers
// UI-SCOPE-001). resolve_probe looks the name up in the net-name map's
// `layout_name` index and falls back to connectivity: the entry whose point
// lies on the selected node.
//
// As landed (M9 R1, task 14.2 naming portion; additive):
//   - node_name follows the selected node through the hierarchy with
//     connect::search_hierarchical, names the node's region in each cell it
//     reaches with the extractor's node regions and labels (extract/node:
//     RegionFinder, attach_labels, node_name), prefixes the instance path,
//     keeps the best candidate by prefer_node_name ("Node name
//     preference order") and strips a global name's path and `!`.
//     Names are std::string throughout: Magic's 256-byte buffers
//     (SimGetNodeName, sim/SimExtract.c:734-767) overflow on long names, a
//     crash fixed in both magic-compat modes. The positional `@=` names of
//     "Fast node names" (getnode fast) are not produced; an `@=` candidate
//     (for instance a map's layoutName) still wins by preference rule 1.
//   - LayoutSelection::naming carries the technology and the extraction
//     style the naming needs (nullptr: node_name fails with SIM-PROBE-002).
//   - selected_node_predicate builds the OnSelectedNode of a selection from
//     the same hierarchical search.
//
// As landed (M9 R5, task 14.2 probes, highlighting and op annotation; core
// view-model form, the waveform viewer is SHELL task 17.2; additive):
//   - probe_vectors resolves a probe to vector names of a completed job's
//     plot (Job::vectors; SIM-PROBE-005 otherwise). A layout net follows
//     "Probing a layout net": the root must be the job's DUT when the job
//     has one (SIM-PROBE-008 `Layout window shows <root>, but job simulated
//     <dut>`), resolve_probe with selected_node_predicate, then the vector
//     `simName` or `v(<simName>)` case-insensitively (SIM-PROBE-009 `Net
//     <name> was not saved in this run`); without a map the node name with
//     `/` replaced by `.` is compared to the vector names the same way. A
//     device current lists the `@<letter>.<path>[<param>]` vectors of the
//     device (`target.name`: its netlist instance path below the DUT, `.` or
//     `/` separated; the path ends at the primitive inside a wrapper
//     subcircuit `x...`), tried below `xdut.` first and then at the top
//     level (a raw deck); none gives SIM-PROBE-010 `No current saved for
//     device <name>; enable "save currents" and run again`. Schematic nets
//     (M9 R7, task 16.2): `target.name` is the net's schem::vector_name;
//     schem::schematic_net_vectors finds `v(<name>)` or `<name>`
//     case-insensitively; none saved gives SIM-PROBE-009.
//   - probe() returns the TraceId of the first vector found: its index in
//     the job's plot, until the viewer (17.2) keeps traces.
//   - trace_highlight gives the layout net of a trace's vector (the map
//     entries whose simName names it: the net and its rnodes, with their
//     points, for the shell to highlight from), or SIM-PROBE-011 (warning)
//     `No layout net for <vector>` (a current, a raw deck).
//   - op_annotations gives the view-only labels of "Operating-point
//     annotation": one per mapped net with a saved vector, at `time` (the
//     3D feed's sampling; ignored for `op`), with format_op_voltage's text.
//     Nothing is written to a cell or a file: they are values the view
//     draws and drops (Magic's IRSIM path painted `RSIM=` labels into the
//     root cell; Hefesto does not).
//
// Owner: SIMPROBE.

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/sim/engine/job.hpp"
#include "hefesto/sim/probe/net_name_map.hpp"

namespace hefesto::db {
class CellDef;
}

namespace hefesto::extract {
class ExtStyle;
}

namespace hefesto::tech {
class Technology;
}

namespace hefesto::sim {

/// Added in M9 R1: what node_name needs besides the layout.
struct NodeNaming {
  const tech::Technology* technology = nullptr;
  const extract::ExtStyle* style = nullptr;  // the current extraction style
  /// `getnode globals` (default on): a best name ending in `!` loses its
  /// path and the `!`.
  bool globals = true;
  /// The magic-compat setting, passed to the connectivity search and the
  /// extractor's label order.
  bool magic_compat = true;
};

/// Selected paint in a layout window: the window's root cell and a point on
/// the node.
struct LayoutSelection {
  const db::CellDef* root = nullptr;
  LayoutPoint point;
  NodeNaming naming;  // added in M9 R1
  /// Added in M9 R7 (SIMLAYOUT): which paint at `point` is the node when
  /// several planes have paint there (a diffusion inside a well). `type`:
  /// the tile type name the netlister's map gives (the `.ext` node's
  /// layer; empty: unknown); `also_on`: points the node must also reach
  /// (other nodes of the same `extresist` network). The node is the first
  /// paint at the point, in plane order, of type `type` (when given) whose
  /// node reaches every point of `also_on`; when none qualifies, the first
  /// paint at the point, as before.
  std::string type;
  std::vector<LayoutPoint> also_on;
};

/// Added in M9 R7 (SIMLAYOUT): the two ends of an `extresist` resistor
/// (its `rnode` points).
struct SegmentEnds {
  LayoutPoint a;
  LayoutPoint b;
};

/// The segment's width across its conductor and that layer's thickness, in
/// µm; nullopt when unknown.
struct SegmentSize {
  std::optional<double> width_um;
  std::optional<double> thickness_um;

  friend bool operator==(const SegmentSize&, const SegmentSize&) = default;
};

/// M9 R7 fix pass (crafted-input limit, standing rule of 2026-11-25; row
/// R7-SIMLAYOUT-7): the search steps segment_sizes spends per call.
inline constexpr std::size_t kSegmentSearchLimit = 10'000'000;

/// Added in M9 R7 (SIMLAYOUT; simulation-ui-and-crossprobe "Data feed to 3D
/// overlays"): the size of each segment of the node of `selection` (found
/// as node_name finds it). The `.res.ext` file keeps no resistor geometry,
/// so it is measured on the layout: a segment runs east-west when its ends
/// differ at least as much in x as in y, else north-south; its conductor is
/// the node's tile of a non-contact type with a resistance class, among
/// those whose closed extent meets the closed bounding box of the ends
/// widened across the direction by a margin of 0, 1, 2, 4, ... units (at
/// most the ends' distance along it; the first margin whose best tile
/// overlaps the whole span ends the search),
/// whose extent along that direction overlaps the ends' span the most
/// (ties: the nearest across it, then search order); the width is that
/// tile's extent across the direction (corner-stitched tiles are maximal
/// horizontal strips, as the tiles extresist measures), the thickness the
/// extraction style's thickness of its type (none when zero).
/// `microns_per_unit` converts internal units. A segment no such tile
/// overlaps has no size. M9 R7 fix pass: the search is indexed and costs at
/// most `search_limit` steps (an index cell or a tile listed in it) per
/// call; segments left when it is spent have no size.
[[nodiscard]] diag::Outcome<std::vector<SegmentSize>> segment_sizes(const LayoutSelection& selection,
                                                                   const std::vector<SegmentEnds>& segments,
                                                                   double microns_per_unit,
                                                                   std::size_t search_limit = kSegmentSearchLimit);

/// True when `point` lies on the selected node, following the node's
/// connectivity through the extracted hierarchy.
using OnSelectedNode = std::function<bool(const LayoutPoint& point)>;

/// The hierarchical node name of the selection, relative to its root cell.
/// Fails with SIM-PROBE-002 without a technology or style, SIM-PROBE-003
/// when the use path does not exist and SIM-PROBE-004 when no paint lies
/// at the point.
[[nodiscard]] diag::Outcome<std::string> node_name(const LayoutSelection& selection);

/// Added in M9 R1: simulation-ui-and-crossprobe "Node name preference order"
/// (efPreferredName): true when `a` is preferred to `b`.
[[nodiscard]] bool prefer_node_name(std::string_view a, std::string_view b, bool globals) noexcept;

/// Added in M9 R1: the predicate of resolve_probe for `selection`: true
/// when a point (its use path from the selection's root and a point in the
/// innermost cell) lies on paint of the selected node. Fails as node_name.
[[nodiscard]] diag::Outcome<OnSelectedNode> selected_node_predicate(const LayoutSelection& selection);

/// The map entry of the selected node: by layout_name first, then the entry
/// whose point satisfies `on_selected_node` (net entries before `extresist`
/// rnode entries, in map order); an error SIM-PROBE-001 ("Net <name> is not
/// in the netlist of this run") when neither finds one. When node_name
/// fails, only the predicate is tried and its error is returned.
[[nodiscard]] diag::Outcome<NetNameEntry> resolve_probe(const NetNameMap& map, const LayoutSelection& selection,
                                                        const OnSelectedNode& on_selected_node);

using TraceId = std::uint32_t;

struct ProbeTarget {
  enum class Kind : std::uint8_t { layout_net, schematic_net, device_current };
  Kind kind = Kind::layout_net;
  LayoutSelection layout;  // layout_net
  std::string name;        // schematic_net: the net; device_current: the device
};

/// Adds the trace of `target` in `job`'s plot. M9 R5: the index in the
/// job's plot of the first vector probe_vectors finds.
[[nodiscard]] diag::Outcome<TraceId> probe(const Job& job, const ProbeTarget& target);

/// Added in M9 R5: what a probe resolves to.
struct ProbeResult {
  /// The vector names in the job's plot: one for a net, every current
  /// vector of a device, in plot order.
  std::vector<std::string> vectors;
  /// The map entry of a layout net (nullopt without a map, or for a device).
  std::optional<NetNameEntry> entry = std::nullopt;
};

/// Added in M9 R5: the vectors of `target` in the completed `job`.
[[nodiscard]] diag::Outcome<ProbeResult> probe_vectors(const Job& job, const ProbeTarget& target);

/// Added in M9 R5: the layout net of a trace (simulation-ui-and-crossprobe
/// "Highlighting the layout net of a trace").
struct NetHighlight {
  std::string cell;                 // the job's DUT: windows rooted there highlight
  std::string layout_name;          // the net
  std::vector<LayoutPoint> points;  // its map entries' points (net first, then rnodes)
};

/// Added in M9 R5: the layout net of `vector` in `job`, or SIM-PROBE-011.
[[nodiscard]] diag::Outcome<NetHighlight> trace_highlight(const Job& job, std::string_view vector);

/// Added in M9 R5: one view-only operating-point label.
struct OpAnnotation {
  std::string layout_name;
  LayoutPoint point;
  double volts = 0.0;
  std::string text;  // format_op_voltage(volts)
};

/// Added in M9 R5: the operating-point labels of `job` at `time` (ignored
/// for an `op` plot), in map order. Fails as OverlayFeed::voltages.
[[nodiscard]] diag::Outcome<std::vector<OpAnnotation>> op_annotations(const Job& job, double time);

/// Added in M9 R5: `<value><prefix>V` with 3 significant digits (`1.20V`,
/// `650mV`, `-3.30V`, `0.00V`); prefixes f p n u m k M G T.
[[nodiscard]] std::string format_op_voltage(double volts);

}  // namespace hefesto::sim
