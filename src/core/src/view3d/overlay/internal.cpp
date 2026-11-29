// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Private helpers of view3d/overlay (internal.hpp).
//
// Owner: OVERLAY (round 7).

#include "view3d/overlay/internal.hpp"

namespace hefesto::view3d::overlay::detail {

std::string_view kind_unit(OverlayKind kind) noexcept {
  switch (kind) {
    case OverlayKind::node_capacitance:
    case OverlayKind::coupling_capacitance:
      return "fF";
    case OverlayKind::resistance_network:
      return "Ω";
    case OverlayKind::current_density:
      return "mA/µm";
    case OverlayKind::ir_drop:
      return "mV";
    case OverlayKind::none:
    case OverlayKind::electromigration:
      return "";
  }
  return "";
}

void push_edge(OverlayScene& scene, const MeshPoint& a, const MeshPoint& b, Rgb rgb, double value,
               const std::string& unit, std::size_t value_index) {
  scene.edges.push_back(OverlayEdge{a[0], a[1], a[2], b[0], b[1], b[2], rgb, value, format_with_unit(value, unit)});
  scene.edge_values.push_back(value_index);
}

void finish_notices(OverlayScene& scene, bool has_cell, std::size_t unplaced, std::string_view what) {
  if (!has_cell) {
    add_notice(scene, "The 3D window's cell is not loaded; nothing is drawn.");
  }
  if (unplaced > 0) {
    add_notice(scene, std::to_string(unplaced) + " " + std::string{what} + ".");
  }
  if (scene.dataset.truncated) {
    add_notice(scene, "Only the first " + std::to_string(scene.dataset.values.size()) + " values are shown.");
  }
  if (scene.truncated) {
    add_notice(scene, "The overlay reached its size limit and is incomplete.");
  }
  scene.truncated = scene.truncated || scene.dataset.truncated;
}

}  // namespace hefesto::view3d::overlay::detail
