// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Helpers shared by the plow rule files (m12-plowing tasks.md 7): 64-bit
// arithmetic clamped to the plane (coordinates are within +-(2^30 - 4),
// so a difference of two fits in 64 bits but not always in an int, which
// Magic's ints would overflow on a crafted layout), the edge of a rule,
// and the rectangle of an edge.
//
// Owner: ENGINE (openspec/changes/m12-plowing design D3).

#pragma once

#include <algorithm>
#include <cstdint>

#include "hefesto/db/geometry.hpp"
#include "hefesto/plow/queue/edge_queue.hpp"
#include "hefesto/tech/types.hpp"

namespace hefesto::plow {

using Wide = std::int64_t;

[[nodiscard]] inline db::Coord clamp_coord(Wide v) noexcept {
  return static_cast<db::Coord>(std::clamp<Wide>(v, db::kMinusInfinity, db::kInfinity));
}

/// e_rect: [x, newx] x [ybot, ytop].
[[nodiscard]] inline db::Rect edge_rect(const Edge& e) noexcept {
  return db::Rect{e.x, e.ybot, e.newx, e.ytop};
}

/// An edge built by a rule from a segment (flags 0, no use).
[[nodiscard]] inline Edge rule_edge(const db::Rect& r, db::Coord newx, tech::PlaneId plane, tech::TileType ltype,
                                    tech::TileType rtype) noexcept {
  Edge e;
  e.x = r.x0;
  e.ybot = r.y0;
  e.ytop = r.y1;
  e.newx = newx;
  e.plane = plane;
  e.ltype = ltype;
  e.rtype = rtype;
  return e;
}

/// x + d clamped to the plane.
[[nodiscard]] inline db::Coord plus(db::Coord x, Wide d) noexcept {
  return clamp_coord(Wide{x} + d);
}

}  // namespace hefesto::plow
