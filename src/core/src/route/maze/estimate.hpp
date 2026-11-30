// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The estimate plane (capability router-maze "Cost estimation"; design
// D11). Magic builds it in a canonical plane and then cuts its space tiles
// with TiSplitX / TiSplitY from the corners of every solid tile, which
// leaves a decomposition no paint can produce; this is a private
// corner-stitched tile set for exactly that: built from the canonical
// tiles of the painted plane, cut as mzSplitTiles cuts, then costed with
// the corner Dijkstra, the corner and straight-shot estimators
// (Q-LEGACY-96 replicate) and the dominance trim. All products and sums are
// 64-bit and saturate (Q-LEGACY-90 fix).
// (Magic ref: mzrouter/mzEstimate.c:201-420, :773-1385, :1406-1495,
// :1524-1914; tiles/tile.c TiSplitX / TiSplitY; tiles/tile.h GOTOPOINT)
//
// Owner: MZ.

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/route/maze/types.hpp"
#include "route/maze/arith.hpp"
#include "route/maze/strip_plane.hpp"

namespace hefesto::route::maze::detail {

/// One estimator (Magic's Estimate).
using Estimator = maze::EstimateTerm;

struct VertexTable;  // the corner Dijkstra's vertex state (estimate.cpp)
class MagicHeap;

class EstimatePlane {
 public:
  /// Builds the plane from `painted` (estimate labels on a horizontal-strip
  /// plane). `space_h`, `space_v`: the minimum active-layer costs (INT_MAX
  /// when no layer is active). `bounds`: Magic's mzBoundingRect (the
  /// Dijkstra sources are the EST_DEST tiles within it).
  void build(const StripPlane& painted, int space_h, int space_v, const db::Rect& bounds);

  /// mzEstimatedCost: the cheapest finite estimator at `p`, or COST_MAX.
  [[nodiscard]] Cost estimate(db::Point p) const;

  /// The tiles in the plane's area-enumeration order (DBSrPaintArea over
  /// TiPlaneRect; the `*mzroute dumpEstimates` order).
  [[nodiscard]] std::vector<maze::EstimateTile> tiles() const;
  [[nodiscard]] std::size_t bytes() const noexcept;

 private:
  using Index = std::uint32_t;
  static constexpr Index kNoTile = 0xffffffffU;  // ends a tile walk
  struct ETile {
    db::Coord x0 = 0;
    db::Coord y0 = 0;
    Index lb = 0;
    Index bl = 0;
    Index tr = 0;
    Index rt = 0;
    tech::TileType type = kFree;
    bool sentinel = false;
    db::Coord sx1 = 0;  // sentinels only: fixed right and top
    db::Coord sy1 = 0;
    int h = 0;
    int v = 0;
    std::vector<Estimator> est;
  };

  [[nodiscard]] db::Coord left(Index t) const noexcept { return tiles_[t].x0; }
  [[nodiscard]] db::Coord bottom(Index t) const noexcept { return tiles_[t].y0; }
  [[nodiscard]] db::Coord right(Index t) const noexcept {
    return tiles_[t].sentinel ? tiles_[t].sx1 : tiles_[tiles_[t].tr].x0;
  }
  [[nodiscard]] db::Coord top(Index t) const noexcept {
    return tiles_[t].sentinel ? tiles_[t].sy1 : tiles_[tiles_[t].rt].y0;
  }
  [[nodiscard]] bool is_space(Index t) const noexcept { return !tiles_[t].sentinel && tiles_[t].type == kFree; }

  // Navigation (tiles/tile.h).
  [[nodiscard]] Index locate(db::Point p, Index from) const noexcept;
  [[nodiscard]] Index locate_left(db::Point p, Index tp) const noexcept;
  [[nodiscard]] Index locate_right(db::Point p, Index tp) const noexcept;
  [[nodiscard]] Index next_right(Index t, db::Coord y) const noexcept;
  [[nodiscard]] Index next_up(Index t, db::Coord x) const noexcept;
  [[nodiscard]] Index next_left(Index t, db::Coord y) const noexcept;
  [[nodiscard]] Index next_down(Index t, db::Coord x) const noexcept;
  [[nodiscard]] Index walk_step(Index tp, const db::Rect& rect) const noexcept;
  [[nodiscard]] Index walk_back(Index tp, const db::Rect& rect) const noexcept;
  Index split_x(Index t, db::Coord x);
  Index split_y(Index t, db::Coord y);

  // Build phases.
  void load(const StripPlane& painted);
  void split_at(db::Point p);
  void split_rays(Index point_tile, db::Point p);
  void assign_costs(int space_h, int space_v);
  void dijkstra(const db::Rect& bounds);
  void relax_up_right(VertexTable& vx, MagicHeap& heap, std::uint32_t v, Index t_loc) const;
  void relax_down_left(VertexTable& vx, MagicHeap& heap, std::uint32_t v, Index t_loc) const;
  void build_corner_estimators(Index t);
  void build_straight_shots(Index t);
  void add_shot(Index t, Index solid, int dir);
  void trim(Index t);

  std::vector<ETile> tiles_;
  std::vector<Index> solids_;  // canonical enumeration order
  std::vector<std::pair<db::Point, Cost>> vertex_costs_;  // sorted by (x, y) after dijkstra
  mutable Index hint_ = 0;
};

/// AlwaysAsGood (exposed for tests): whether `e1` is always at least as
/// good as `e2` on tile `r`; rewrites `e2`'s zero-cost coordinate first, as
/// Magic does.
[[nodiscard]] bool always_as_good(const Estimator& e1, Estimator& e2, const db::Rect& r);

}  // namespace hefesto::route::maze::detail
