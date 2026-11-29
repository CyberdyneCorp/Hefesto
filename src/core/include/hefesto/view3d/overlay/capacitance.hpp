// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Node and coupling capacitance overlays from M7's `.ext` output
// (hefesto-3d-visualization "Parasitic and field overlays", scenarios
// "Capacitance heat map", "Coupling markers filtered by threshold",
// "Overlay without extraction data"; openspec/changes/m10-3d-view/design.md
// D16, task 15.2).
//
// read_capacitance reads the rendered cell's `.ext` file and the files it
// uses with extflat::read (the session's magic-compat in ReadOptions,
// coordinates unscaled so node locations are in database units, the
// default ReadLimits = E1) and flattens them with EF_FLATNODES |
// EF_FLATCAPS. Values are kept as the reader gives them, converted from aF
// to fF (/ 1000); nothing is recomputed:
// - each flat node: its preferred name, its layer and root-coordinate
//   location (the seed of its geometry), its own capacitance to ground
//   (FlatNode::raw_cap);
// - each coupling capacitor of EFVisitCaps (FlatCap, between two node
//   names).
//
// capacitance_scene colors each net by its total capacitance, the sum of
// its capacitance to ground and of the coupling capacitors it is a
// terminal of (proposed Q-MISC-94: the spec says "its total capacitance
// from the `.ext` data"), on heat_map() with the legend in fF.
// coupling_scene draws one marker edge per coupling capacitor whose |C| is
// at least the threshold (fF), from one net's node position to the
// other's, colored by |C| on heat_map() over the range of |C| (the
// legend's min and max); none below the threshold. The marker's value and
// label keep the signed C.
//
// Both magic-compat modes give the same scene (native); the setting only
// reaches the `.ext` reader and the `connect` searches.
//
// Owner: OVERLAY (round 7).

#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cell/search_path.hpp"
#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/extflat/read.hpp"
#include "hefesto/view3d/overlay/geometry.hpp"
#include "hefesto/view3d/overlay/scene.hpp"

namespace hefesto::view3d::overlay {

/// One flat node of the `.ext` data.
struct CapNode {
  std::string name;      // the preferred hierarchical name
  std::string layer;     // the `.ext` layer name ("space" when none)
  db::Point location;    // root coordinates (database units)
  double cap_fF = 0.0;   // to ground
  bool substrate = false;
};

/// One coupling capacitor between two flat nodes.
struct Coupling {
  std::string a;
  std::string b;
  double cap_fF = 0.0;
};

struct CapacitanceData {
  std::string cell;
  std::vector<CapNode> nodes;       // EFVisitNodes order
  std::vector<Coupling> couplings;  // EFVisitCaps order
  /// Nodes or couplings past E3 were dropped.
  bool truncated = false;
};

struct CapacitanceOptions {
  bool magic_compat = true;
  /// E1: extflat's defaults (1 GiB per file, 16 MiB per line, 2^20 files,
  /// ...).
  extflat::ReadLimits limits{};
  /// E3: nodes and couplings kept, each.
  std::size_t max_values = kMaxDatasetValues;
};

/// Reads `<cell>.ext` (and the files it uses) through `ctx`. Fails with
/// VIEW3D-OVERLAY-001 naming the file and the reader's reason when the
/// data cannot be read or flattened (no `.ext`, a format error, a cap of
/// E1); the reader's own messages go to `ctx.sink`.
[[nodiscard]] diag::Outcome<CapacitanceData> read_capacitance(cell::LookupContext& ctx, std::string_view cell,
                                                              const CapacitanceOptions& options = {});

/// The scene of "Overlay without extraction data": no geometry, the reason
/// (e.g. read_capacitance's error text) as the notice, the legend titled
/// for `kind` with no range.
[[nodiscard]] OverlayScene missing_data_scene(OverlayKind kind, const std::string& reason);

/// The "Capacitance heat map" scene (kind node_capacitance).
[[nodiscard]] OverlayScene capacitance_scene(const MeshModel& mesh, const editor::EditorState& editor,
                                             const WindowState& window, const CapacitanceData& data,
                                             const GeometryOptions& options = {});

/// The coupling scene (kind coupling_capacitance): markers for couplings
/// with |C| >= threshold_fF.
[[nodiscard]] OverlayScene coupling_scene(const MeshModel& mesh, const editor::EditorState& editor,
                                          const WindowState& window, const CapacitanceData& data,
                                          double threshold_fF, const GeometryOptions& options = {});

/// The total capacitance of each node (fF), parallel to data.nodes: its
/// capacitance to ground plus the coupling capacitors it is a terminal of.
[[nodiscard]] std::vector<double> total_capacitance(const CapacitanceData& data);

}  // namespace hefesto::view3d::overlay
