// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Current density from an imported M9 simulation result
// (hefesto-3d-visualization "Parasitic and field overlays": "Field dataset
// shown unrecomputed"; openspec/changes/m10-3d-view/design.md D16, task
// 15.4; M9's feed: simulation-ui-and-crossprobe "Data feed to 3D
// overlays", sim::OverlayFeed).
//
// A SimFieldSource joins M9's per-resistor edge currents at one time point
// with the rendered cell's `extresist` network (resistance.hpp, the
// `<cell>.res.ext` the simulation deck was written from):
// - each sim::EdgeCurrent is placed on the `resist` edge between its node1
//   and node2, with the placement rules of resistance_scene (an rnode at
//   its location and layer; a name that is no rnode at the `.ext` node of
//   that name when the capacitance data is given);
// - it becomes one FieldSample: area = the bounding rectangle of the two
//   endpoint locations widened to at least one internal unit each way (to
//   the left or below at the largest coordinate), type = the first
//   endpoint's layer tile type (the second's when the first has none;
//   nullopt when neither names a tile type: the whole drawn stack), key =
//   `<net>:<node1>-<node2>`, value = linear_density (Jw, mA/µm) exactly as
//   M9 gives it (nothing is recomputed: no division of amps by a width);
// - its net (FieldSet::net_seeds, Q-MISC-119, approved 2026-11-30): the
//   seeds of the edge's net, in order the `.ext` node named EdgeCurrent::net
//   (its layer and location, when the capacitance data is given and the
//   layer is a tile type) and each endpoint whose layer is a tile type.
//   field_scene draws the edge over the tiles of that net (found through
//   `connect`, as the capacitance overlay finds a net) inside the area,
//   each cut to the area at its own layer's heights, so a diagonal or
//   L-shaped resistor no longer covers other nets' geometry in its box
//   nor the full stack. When no seed gives a tile in the area (no `.ext`
//   data and Magic's untyped rnodes, a seed on no material, or a box that
//   misses the net) the edge falls back to the area over the endpoint
//   type's heights (the whole stack for Magic's layer 0) and is counted
//   in the scene notice, so no edge with a value disappears;
// - an edge without linear_density becomes a NaN sample (drawn in
//   kNoDataColor, counted in FieldSet::no_value); an edge naming a node
//   with no position is not drawn (FieldSet::no_position). Neither is ever
//   derived from `amps`.
// The scene (field_scene) colors by |value| over the range of |value|; the
// value and its label keep M9's sign (positive from node1 to node2).
//
// Time point: the caller passes it (the 3D screen's default is the last
// point of the job's plot scale; an operating point ignores it); it is
// FieldSet::time and the legend notice says "At t = <time> s.".
//
// A feed failure (for example SIM-PROBE-007 for a job without a net-name
// map) is VIEW3D-OVERLAY-005 naming the run and the reason, returned by load();
// the 3D view keeps drawing.
//
// Limits: the edge-current vector is untrusted input; at most E3 (2^22)
// edges are read, the rest is dropped (FieldSet::truncated, a notice);
// field_scene keeps E4. Native; the same in both magic-compat modes (the
// heights follow NetGeometry's rules).
//
// Owner: OVERLAY (round 8).

#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/sim/engine/job.hpp"
#include "hefesto/sim/probe/overlay_feed.hpp"
#include "hefesto/tech/technology.hpp"
#include "hefesto/view3d/overlay/capacitance.hpp"
#include "hefesto/view3d/overlay/dataset.hpp"
#include "hefesto/view3d/overlay/field.hpp"
#include "hefesto/view3d/overlay/resistance.hpp"

namespace hefesto::view3d::overlay {

/// The edge currents of one run at a time point (seconds).
using EdgeCurrentFeed = std::function<diag::Outcome<std::vector<sim::EdgeCurrent>>(double time)>;

/// A feed over M9's sim::OverlayFeed::currents for `job` (both copied).
[[nodiscard]] EdgeCurrentFeed overlay_feed_currents(const sim::OverlayFeed& feed, const sim::Job& job);

/// E3 applied to the edge currents read from a feed.
inline constexpr std::size_t kMaxFieldEdges = kMaxDatasetValues;

struct SimFieldOptions {
  std::string run_id;
  std::string qualifier;       // "estimated", "approximate" or empty
  std::optional<double> time;  // seconds; nullopt for an operating point (the feed gets 0)
  std::size_t max_edges = kMaxFieldEdges;
};

class SimFieldSource final : public FieldSource {
 public:
  /// `technology` (may be null) maps the layers to tile types; `ext_nodes`
  /// (may be null) places endpoints that are no rnode and gives each
  /// edge's net seed (Q-MISC-119). Neither is kept.
  SimFieldSource(EdgeCurrentFeed feed, const ResistanceNetwork& network, const tech::Technology* technology,
                 SimFieldOptions options, const CapacitanceData* ext_nodes = nullptr);

  /// {current_density}.
  [[nodiscard]] std::vector<FieldQuantity> quantities() const override;
  /// The current-density samples at the time point; VIEW3D-OVERLAY-005
  /// when the feed fails or for another quantity.
  [[nodiscard]] diag::Outcome<FieldSet> load(FieldQuantity quantity) const override;

 private:
  struct Place {
    db::Point location;
    std::optional<tech::TileType> type;
  };

  /// The seeds of the edge between `a` and `b` on `net` (Q-MISC-119).
  [[nodiscard]] std::vector<NetSeed> net_seeds(const std::string& net, const Place& a, const Place& b) const;

  EdgeCurrentFeed feed_;
  SimFieldOptions options_;
  std::unordered_map<std::string, Place> places_;
  /// The `.ext` node of each net name whose layer is a tile type.
  std::unordered_map<std::string, NetSeed> net_nodes_;
};

}  // namespace hefesto::view3d::overlay
