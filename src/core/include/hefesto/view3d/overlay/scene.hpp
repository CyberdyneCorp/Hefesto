// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// What an overlay draws (openspec/changes/m10-3d-view/design.md D16, task
// 15.1): colored prisms over net or region geometry, edges with values
// (resistors, coupling markers) and the legend. Vulkan-free plain data; the
// renderer and the desktop screen code against these field names.
//
// Coordinates, as view3d::NetOverlayPrism and render::OverlayPrism:
// - x and y in ABSOLUTE mesh units (root coordinates times
//   MeshModel::units_per_root);
// - z in unscaled stack draw heights (LayerStack::draw_height /
//   tile_height: a layer of draw height (h, t) spans h to h + t), so the
//   renderer scales them by s_z as it does the layers.
//
// Owner: OVERLAY (round 7).

#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "hefesto/view3d/overlay/dataset.hpp"
#include "hefesto/view3d/overlay/legend.hpp"

namespace hefesto::view3d::overlay {

/// One colored box: a net tile at its own layer's heights, or a field
/// sample's region.
struct ColoredPrism {
  float x0 = 0.0F;
  float y0 = 0.0F;
  float x1 = 0.0F;
  float y1 = 0.0F;
  float z_bottom = 0.0F;
  float z_top = 0.0F;
  Rgb rgb{};

  friend bool operator==(const ColoredPrism&, const ColoredPrism&) = default;
};

/// One edge: a resistor between its two network nodes, or a coupling
/// marker between two nets; `value` in the dataset's unit and `label` its
/// formatted text with the unit.
struct OverlayEdge {
  float x0 = 0.0F;
  float y0 = 0.0F;
  float z0 = 0.0F;
  float x1 = 0.0F;
  float y1 = 0.0F;
  float z1 = 0.0F;
  Rgb rgb{};
  double value = 0.0;
  std::string label;

  friend bool operator==(const OverlayEdge&, const OverlayEdge&) = default;
};

struct OverlayScene {
  std::vector<ColoredPrism> prisms;
  std::vector<OverlayEdge> edges;
  Legend legend;
  /// Why the scene is empty or incomplete (missing extraction data, a cap
  /// reached, nets or nodes without geometry), for the front end to show;
  /// empty when there is nothing to say.
  std::string notice;
  /// A cap of E3/E4 cut the scene.
  bool truncated = false;

  // Additions beyond the round-7 contract (readouts and the dropdown).

  OverlayKind kind = OverlayKind::none;
  /// The values shown (one per net, element or sample), unrecomputed.
  Dataset dataset;
  /// Parallel to `prisms`: the index in dataset.values of each prism's
  /// value (for a pick readout).
  std::vector<std::size_t> prism_values;
  /// Parallel to `edges`: the index in dataset.values of each edge's value.
  std::vector<std::size_t> edge_values;
};

}  // namespace hefesto::view3d::overlay
