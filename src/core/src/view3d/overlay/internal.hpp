// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Private helpers of view3d/overlay: the diagnostic codes, the unit of each
// overlay kind, edges and the scene notices.
//
// Owner: OVERLAY (round 7).

#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#include "hefesto/view3d/overlay/geometry.hpp"
#include "hefesto/view3d/overlay/scene.hpp"

namespace hefesto::view3d::overlay::detail {

inline constexpr std::string_view kNoExtData = "VIEW3D-OVERLAY-001";
inline constexpr std::string_view kNoResData = "VIEW3D-OVERLAY-002";
inline constexpr std::string_view kCapReached = "VIEW3D-OVERLAY-003";
inline constexpr std::string_view kMalformed = "VIEW3D-OVERLAY-004";

/// The ticks of a scene's legend.
inline constexpr int kDefaultTicks = 5;

/// The unit an overlay kind's legend shows when it has no data.
[[nodiscard]] std::string_view kind_unit(OverlayKind kind) noexcept;

/// Appends one edge from `a` to `b` with its value, label and value index.
void push_edge(OverlayScene& scene, const MeshPoint& a, const MeshPoint& b, Rgb rgb, double value,
               const std::string& unit, std::size_t value_index);

/// The common notices: no rendered cell, `unplaced` items ("<n> <what>."),
/// a cap of E3/E4 reached.
void finish_notices(OverlayScene& scene, bool has_cell, std::size_t unplaced, std::string_view what);

}  // namespace hefesto::view3d::overlay::detail
