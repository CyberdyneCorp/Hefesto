// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The CPU side of VulkanMesh3dRenderer's heat-map and edge-overlay passes
// (task 15.1, design D16; private to hefesto_render_vk): the frame's chunk
// matrix (shared with project_to_window, so labels land where the frame
// draws) and the GPU instances of DrawParams::heat_prisms and
// overlay_edges, relative to the first drawn instance's corner so float32
// keeps their precision far out on a large die. Owner: RENDER3D.

#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <vector>

#include "hefesto/render/mesh3d_renderer.hpp"
#include "hefesto/view3d/camera/view_state.hpp"
#include "mesh3d_pipelines_vk.hpp"

namespace hefesto::render::mesh3d {

using Mat = std::array<double, 16>;  // column-major

/// clip = m * S(s, s, 1) * T(ox, oy, 0) * diag(1, 1, -1) (s:
/// DrawParams::xy_scale), then GL clip -> Vulkan clip: y down and depth
/// (w - z') / 2 (z' grows toward the viewer, CAMERA). Magic's model has
/// z = -h * s_z, so Magic's viewer sees the physical underside; CAMERA's
/// matrix is applied to the model mirrored in z (the displayed scene, z
/// growing with the height), so projection and depth agree that the viewer
/// is on the side of the higher layers (R1, Q-MISC-81; Q-MISC-84, both
/// modes). The mirror reverses every winding, so the pipelines' front faces
/// are the clockwise ones (mesh3d_pipelines.cpp).
[[nodiscard]] Mat chunk_matrix(const view3d::Matrix4& m, double ox, double oy, double s);

/// DrawParams::xy_scale, or 1 when it is not a positive finite number.
[[nodiscard]] double xy_scale_of(const DrawParams& p);

/// GPU instances of an overlay, relative to `origin` (mesh units, absolute:
/// DrawParams::overlay_origin plus the first drawn instance's corner).
template <typename Gpu>
struct Instances {
  std::array<double, 2> origin{0.0, 0.0};
  std::vector<Gpu> gpu;
  bool truncated = false;  // the input exceeded its limit
};

/// The drawable heat prisms (finite, corners and z ordered) among the first
/// kMaxHeatPrisms of `prisms` (relative to `origin`).
[[nodiscard]] Instances<GpuHeat> heat_instances(std::span<const ColoredPrism> prisms,
                                                const std::array<double, 2>& origin);

/// The drawable edges (finite) among the first kMaxOverlayEdges of `edges`.
[[nodiscard]] Instances<GpuEdge> edge_instances(std::span<const OverlayEdge> edges,
                                                const std::array<double, 2>& origin);

/// DrawParams::heat_alpha clamped to 0..1; 1 when it is not finite.
[[nodiscard]] float heat_alpha_of(const DrawParams& p);

/// DrawParams::edge_width_px clamped to kMinEdgeWidthPx..kMaxEdgeWidthPx;
/// kDefaultEdgeWidthPx when it is not finite.
[[nodiscard]] float edge_width_of(const DrawParams& p);

}  // namespace hefesto::render::mesh3d
