// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Net and point geometry for overlays (openspec/changes/m10-3d-view/design.md
// D16, tasks 15.1-15.4). A net is found through `connect` from a seed (an
// extraction node's layer and location, root coordinates) by a
// hierarchical search of the window's rendered cell, and each of its
// tiles becomes a ColoredPrism at its OWN layer's draw heights (h to h + t
// of the tile's type in the layout-layer stack; unlike net_overlay, which
// spans the whole stack), x and y in absolute mesh units, clipped to the
// window's cut box. A contact appears once (its home plane); a split tile
// as its bounding box. A seed whose material is already part of an earlier
// net is not searched again, so two extraction nodes of one net never draw
// two coplanar prisms.
//
// Heights. The layout-layer stack's heights (internal units in both
// settings) are used in both window modes, brought into the units the
// window draws its own stack in: in mask-layer mode with magic-compat ON
// the drawn mask heights are the `render` values as stored (µm,
// Q-MISC-72) and the tab's s_z is divided by µm per internal unit (task
// 17.2, approved 2026-11-26), so the layout heights are multiplied by the
// stack's µm per internal unit (LayerStack::microns_per_unit; unchanged
// when it is unknown); with it OFF, and in layout-layer mode, they are in
// internal units already, as the drawn heights are. (x and y are scaled
// by the mesh's units_per_root.) In mask-layer mode a prism sits at its
// tile type's extract heights, which match a mask layer's drawn heights
// when the output style's `render` values are the same physical heights.
// A seed at the largest coordinate takes the 1x1 rectangle to its left or
// below (no signed overflow, both modes).
//
// add_net_within (Q-MISC-119, approved 2026-11-30) draws only the part of
// a net inside a rectangle; the current-density overlay uses it to put a
// resistor edge on its net's conducting geometry within the bounding box
// of the edge's two `rnode` positions.
//
// Limits (E4, approved under the standing crafted-input limit rule of
// 2026-11-25, recommended values, both magic-compat modes): at most 2^20
// prisms, 2^20 edges and markers, and 2^24 tile visits of the net
// searches per scene; reaching one cuts the scene (truncated, with a
// notice).
//
// Owner: OVERLAY (round 7).

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/tech/technology.hpp"
#include "hefesto/view3d/mesh/mesh_model.hpp"
#include "hefesto/view3d/overlay/scene.hpp"
#include "hefesto/view3d/stack/layer_stack.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::view3d {
struct WindowState;
}

namespace hefesto::view3d::overlay {

struct GeometryLimits {
  std::size_t max_prisms = std::size_t{1} << 20;
  std::size_t max_edges = std::size_t{1} << 20;  // edges and markers
  std::uint64_t max_tile_visits = std::uint64_t{1} << 24;
};

struct GeometryOptions {
  /// The session's setting, passed to the `connect` searches.
  bool magic_compat = true;
  /// The layout-layer stack the heights come from; nullptr: the editor's
  /// (view3d::layout_stack).
  const LayerStack* stack = nullptr;
  GeometryLimits limits;
};

/// A point of an extraction node: its root-coordinate location (the
/// lower-left corner of the node's 1x1 location rectangle) and its layer.
struct NetSeed {
  db::Point location;
  tech::TileType type = tech::kSpace;
};

/// A point in mesh space (x, y absolute mesh units, z draw height).
using MeshPoint = std::array<float, 3>;

/// Builds the prisms of a scene net by net, keeping the E4 counts.
class NetGeometry {
 public:
  NetGeometry(const MeshModel& mesh, const editor::EditorState& editor, const WindowState& window,
              const GeometryOptions& options);
  ~NetGeometry();
  NetGeometry(const NetGeometry&) = delete;
  NetGeometry& operator=(const NetGeometry&) = delete;
  NetGeometry(NetGeometry&&) noexcept;
  NetGeometry& operator=(NetGeometry&&) noexcept;

  /// Appends the prisms of the net under `seed`, colored `rgb`, each with
  /// `value_index` in `prism_values`. Returns the number of prisms added:
  /// 0 when the seed has no material, the window has no rendered cell, the
  /// net was drawn already, or a cap was reached.
  std::size_t add_net(const NetSeed& seed, Rgb rgb, std::size_t value_index);

  /// Appends one prism over `area` (root coordinates, clipped to the cut
  /// box) at the draw heights of `type` (the whole drawn stack when
  /// `type` is nullopt or has no height). False when clipped away or the
  /// prism cap is reached.
  bool add_region(const db::Rect& area, std::optional<tech::TileType> type, Rgb rgb, std::size_t value_index);

  /// Appends a prism for each tile of the net under `seed` that overlaps
  /// `area` (root coordinates), cut to `area` and to the cut box, at the
  /// tile type's own draw heights (Q-MISC-119: a current-density resistor
  /// edge drawn over its net's conducting geometry). Unlike add_net, a net
  /// may be drawn by many calls: its tiles are searched once per seed and
  /// kept for later calls. Returns the number of prisms added: 0 when the
  /// seed has no material, the window has no rendered cell, no tile of the
  /// net lies in `area`, or a cap was reached.
  std::size_t add_net_within(const NetSeed& seed, const db::Rect& area, Rgb rgb, std::size_t value_index);

  /// The mesh-space point of `location` (the center of its 1x1 rectangle)
  /// at the middle of `type`'s draw heights, or at the top of the drawn
  /// stack when `type` is nullopt.
  [[nodiscard]] MeshPoint point(db::Point location, std::optional<tech::TileType> type) const;

  /// A cap of E4 was reached.
  [[nodiscard]] bool truncated() const noexcept;
  /// The window's rendered cell exists.
  [[nodiscard]] bool has_cell() const noexcept;

  /// Moves the prisms and their value indices into `scene`.
  void take_into(OverlayScene& scene);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

/// The tile type of an extraction layer name (`.ext` node layer: a long or
/// short type name of the technology), nullopt when unknown or "space".
[[nodiscard]] std::optional<tech::TileType> layer_type(const tech::Technology& tech, const std::string& layer);

/// Appends `notice` to `scene.notice` as a new sentence.
void add_notice(OverlayScene& scene, const std::string& notice);

}  // namespace hefesto::view3d::overlay
