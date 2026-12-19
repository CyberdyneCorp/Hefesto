// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Private corner-stitched tile plane behind db::Plane (decision X-1;
// capability layout-geometry-model). A faithful port of Magic's tile module
// and of the paint-plane algorithms that the exact tile decomposition and
// enumeration order depend on.
//
// Ported from Magic VLSI 8.3.694 (fc5daa9e): tiles/tile.h, tiles/tile.c,
// tiles/search.c, database/DBpaint.c, database/DBtiles.c. Magic is
// Copyright (C) 1985, 1990 Regents of the University of California, with a
// permissive license (see THIRD_PARTY_NOTICES.md, capability
// hefesto-licensing).
//
// Owner: MODEL (openspec/changes/m1-core-viewer/design.md, D2).

#pragma once

#include <cstdint>
#include <atomic>
#include <deque>
#include <functional>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/db/plane.hpp"
#include "hefesto/util/function_ref.hpp"

namespace hefesto::db::detail {

/// Magic's TileType word stored in a tile body (database/database.h.in:139-143).
using Body = std::uint32_t;
inline constexpr Body kDiagonalBit = 0x40000000U;
inline constexpr Body kSideBit = 0x20000000U;
inline constexpr Body kDirectionBit = 0x10000000U;
inline constexpr Body kLeftMask = 0x00003fffU;
inline constexpr Body kRightMask = 0x0fffc000U;
inline constexpr Body kBoundaryBody = 0xffffffffU;  // TiSetBody(tile, -1)
inline constexpr unsigned kRightShift = 14;

[[nodiscard]] constexpr bool is_split(Body b) noexcept { return (b & kDiagonalBit) != 0; }
[[nodiscard]] constexpr Body left_type(Body b) noexcept { return b & kLeftMask; }
[[nodiscard]] constexpr Body right_type(Body b) noexcept { return is_split(b) ? (b & kRightMask) >> kRightShift : (b & kLeftMask); }
[[nodiscard]] constexpr int direction(Body b) noexcept { return (b & kDirectionBit) != 0 ? 1 : 0; }
[[nodiscard]] constexpr Body split_body(Body left, Body right, int dir) noexcept {
  return left | (right << kRightShift) | kDiagonalBit | (dir != 0 ? kDirectionBit : 0U);
}

struct Tile {
  Body body = 0;
  Tile* lb = nullptr;  // left-bottom corner stitch (below, leftmost)
  Tile* bl = nullptr;  // bottom-left corner stitch (left, lowest)
  Tile* tr = nullptr;  // top-right corner stitch (right, topmost)
  Tile* rt = nullptr;  // right-top corner stitch (above, rightmost)
  Coord x = 0;         // LEFT
  Coord y = 0;         // BOTTOM
  /// ti_client (tiles/tile.h:73): run-scoped scratch of the extractor and
  /// extresist (m7 design D6). Not part of the plane's value: copies,
  /// comparisons, undo and the writers ignore it; a new or reused tile
  /// starts at kClientDefault (TiSplitX, TiAlloc).
  std::uintptr_t client = kClientDefault;
};

// One pointer more than the stitches and the coordinates, as Magic's Tile
// (m7 design R3: the iPad memory bound assumes 56 bytes per tile on 64-bit
// targets; growing it needs a new measurement).
static_assert(sizeof(void*) != 8 || sizeof(Tile) == 56, "detail::Tile grew beyond its measured size");

[[nodiscard]] inline Coord left(const Tile* t) noexcept { return t->x; }
[[nodiscard]] inline Coord bottom(const Tile* t) noexcept { return t->y; }
[[nodiscard]] inline Coord right(const Tile* t) noexcept { return t->tr->x; }
[[nodiscard]] inline Coord top(const Tile* t) noexcept { return t->rt->y; }
[[nodiscard]] inline Rect tile_rect(const Tile* t) noexcept { return Rect{left(t), bottom(t), right(t), top(t)}; }

/// CANMERGE_X / CANMERGE_Y of DBpaint.c.
[[nodiscard]] inline bool can_merge_y(const Tile* a, const Tile* b) noexcept {
  return left(a) == left(b) && a->body == b->body && !is_split(a->body) && right(a) == right(b);
}
[[nodiscard]] inline bool can_merge_x(const Tile* a, const Tile* b) noexcept {
  return bottom(a) == bottom(b) && a->body == b->body && !is_split(a->body) && top(a) == top(b);
}

/// A search visitor: the tile and its side bits; true stops the search.
using TileFn = util::FunctionRef<bool(Tile*, Body)>;

/// One paint/erase result row indexed by the existing type.
using ResultRow = PaintRow;

/// The tile plane: four boundary tiles at infinity around the internal
/// tiles (TiNewPlane), with Magic's split/join primitives. Tiles freed by
/// joins stay allocated until end_operation(), mirroring Magic's delayed
/// frees, so pointers read after a join remain valid.
class TilePlane {
 public:
  TilePlane();  // DBNewPlane(TT_SPACE)
  ~TilePlane() = default;
  TilePlane(const TilePlane&) = delete;
  TilePlane& operator=(const TilePlane&) = delete;
  TilePlane(TilePlane&&) = delete;
  TilePlane& operator=(TilePlane&&) = delete;

  /// Deep copy of `other`'s tiles into this (fresh) plane.
  void copy_from(const TilePlane& other);

  /// The search hint (pl_hint). Searches update it even though they only
  /// read the plane, so readers holding the database lock shared (the DRC
  /// worker, scene building) race on it: it is a relaxed atomic. It only
  /// speeds up point location; results never depend on it.
  [[nodiscard]] Tile* hint() const noexcept { return hint_.load(std::memory_order_relaxed); }
  void set_hint(Tile* t) noexcept { hint_.store(t, std::memory_order_relaxed); }

  Tile* split_x(Tile* tile, Coord x);  // TiSplitX: returns the new right tile
  Tile* split_y(Tile* tile, Coord y);  // TiSplitY: returns the new top tile
  void join_x(Tile* keep, Tile* gone);  // TiJoinX (+ delayed free)
  void join_y(Tile* keep, Tile* gone);  // TiJoinY (+ delayed free)
  /// The same, counting stitch steps or not as `kCount` says rather than
  /// as counts_steps() does: the rectangle painter picks the variant once
  /// per paint instead of once per split or join.
  template <bool kCount>
  Tile* split_x_counted(Tile* tile, Coord x);
  template <bool kCount>
  Tile* split_y_counted(Tile* tile, Coord y);
  template <bool kCount>
  void join_x_counted(Tile* keep, Tile* gone);
  template <bool kCount>
  void join_y_counted(Tile* keep, Tile* gone);
  /// TiJoinY of `a` and `b` (in either order) that keeps whichever has
  /// more tiles along its left and right sides, and returns it. The merged
  /// tile is the same either way; only its address differs. TiJoinY
  /// re-stitches every side neighbour of the tile it frees, so painting a
  /// column of strips that merge one by one into the tile above them cost
  /// the square of the column (security.md M5-S10); this costs twice the
  /// smaller side count. A `b` with few side neighbours is freed as
  /// TiJoinY would free it, without comparing the two. `kCount` as for
  /// join_y_counted.
  template <bool kCount>
  Tile* join_y_cheap(Tile* a, Tile* b);

  /// The neighbours the splits, joins and paint merges have re-stitched or
  /// stepped over while counting (never reset). A paint's work grows with
  /// the tiles along the edges it cuts, not with the tiles it paints;
  /// non-Manhattan read paints are bounded by it (NMBudget::steps).
  [[nodiscard]] std::uint64_t stitch_steps() const noexcept { return stitch_steps_; }
  void add_stitch_steps(std::uint64_t n) noexcept {
    if (counting_) {
      stitch_steps_ += n;
    }
  }
  /// Counting is on only while a step-bounded paint runs (StepCounting):
  /// the count costs an instruction per neighbour, which every other paint
  /// (a whole GDS or OASIS read) would pay for nothing.
  [[nodiscard]] bool counts_steps() const noexcept { return counting_; }
  void set_counts_steps(bool on) noexcept { counting_ = on; }

  /// Releases the tiles freed during the operation.
  void end_operation();

  /// One of the four boundary tiles at infinity around the plane.
  [[nodiscard]] bool is_boundary(const Tile* t) const noexcept {
    return t == left_ || t == top_ || t == right_ || t == bottom_;
  }
  /// The corner tile beyond the boundary, which has no stitches.
  [[nodiscard]] bool is_infinity(const Tile* t) const noexcept { return t == infinity_; }
  /// Any tile that is not an internal tile.
  [[nodiscard]] bool is_outside(const Tile* t) const noexcept { return is_infinity(t) || is_boundary(t); }

  /// Visits every internal tile (for copy, statistics and tests).
  void for_each_tile(util::FunctionRef<void(const Tile*)> visit) const;

  /// The bounding box of the tiles with a non-space side (a null Rect when
  /// there is none), from the tiles along the plane's left and right sides
  /// only, as DBBoundPlane (database/DBtiles.c): its cost grows with the
  /// horizontal bands of the plane, not with its tiles.
  [[nodiscard]] Rect nonspace_bounds() const;

  /// The split-tile fractures and joins of the operations are appended to
  /// `log` while it is set (Plane::record_splits).
  void set_split_log(std::vector<SplitEdit>* log) noexcept { split_log_ = log; }
  /// dbSplitUndo (`join` false, the tile before the cut) / dbJoinUndo
  /// (`join` true, the merged tile) of split tile `body` over `area`.
  void note_split(bool join, const Rect& area, Body body);

  /// Whether a split tile may exist: set by the first non-Manhattan paint
  /// and kept by copy_from(), never cleared. A Manhattan paint keeps a
  /// tile split only when it was split before, so a plane without the flag
  /// has no split tile and DBMergeNMTiles has nothing to merge in it.
  [[nodiscard]] bool may_have_split_tiles() const noexcept { return may_have_split_; }
  void note_split_tiles() noexcept { may_have_split_ = true; }

 private:
  Tile* alloc();
  void free_later(Tile* t) { pending_.push_back(t); }
  // One step of a split or join loop, counted only by the kCount variant.
  template <bool kCount>
  void step() noexcept {
    if constexpr (kCount) {
      ++stitch_steps_;
    }
  }

  std::deque<Tile> storage_;
  std::vector<Tile*> free_;
  std::vector<Tile*> pending_;
  Tile* left_ = nullptr;
  Tile* top_ = nullptr;
  Tile* right_ = nullptr;
  Tile* bottom_ = nullptr;
  Tile* infinity_ = nullptr;
  std::atomic<Tile*> hint_{nullptr};
  std::uint64_t stitch_steps_ = 0;
  std::vector<SplitEdit>* split_log_ = nullptr;
  bool may_have_split_ = false;
  bool counting_ = false;
};

/// Turns the stitch-step count of `plane` on for its lifetime (restoring
/// the previous state after), around a step-bounded paint.
class StepCounting {
 public:
  explicit StepCounting(TilePlane& plane) noexcept : plane_(plane), was_(plane.counts_steps()) {
    plane_.set_counts_steps(true);
  }
  ~StepCounting() { plane_.set_counts_steps(was_); }
  StepCounting(const StepCounting&) = delete;
  StepCounting& operator=(const StepCounting&) = delete;
  StepCounting(StepCounting&&) = delete;
  StepCounting& operator=(StepCounting&&) = delete;

 private:
  TilePlane& plane_;
  const bool was_;
};

/// The view of internal tile `t` as the plane reports it: `dinfo` is 0,
/// kDiagonalBit (left side) or kDiagonalBit|kSideBit (right side).
[[nodiscard]] TileView view_of(const Tile* t, Body dinfo);

/// GOTOPOINT: the tile containing `p` (bottom and left edges inclusive).
[[nodiscard]] Tile* goto_point(Tile* tp, Point p) noexcept;

/// The area-enumeration step shared by DBSrPaintArea and the paint loops:
/// from the tile just processed (`clip_top` is min(TOP at entry, area.y1)),
/// the next tile to enumerate, or nullptr when the enumeration is complete.
[[nodiscard]] Tile* area_next(Tile* tile, const Rect& area, Coord clip_top) noexcept;

/// The first tile of an area enumeration, or nullptr if none.
[[nodiscard]] Tile* area_first(TilePlane& plane, const Rect& area) noexcept;

// --- Paint algorithms (paint_plane.cpp, nm_split.cpp, nm_paint.cpp) ---

/// DBPaintPlane0 with method PAINT_NORMAL.
void paint_plane(TilePlane& plane, const Rect& area, const ResultRow& row);

/// DBNMPaintPlane0: `exact` carries the diagonal, direction and side bits
/// (0 = a Manhattan rectangle). `magic_compat` false rounds both diagonals
/// half up (Q-MODEL-3). Returns true when a 1x1 area was filled because the
/// triangle could not be quartered further (Magic returns 1: off grid).
bool nm_paint_plane(TilePlane& plane, Body exact, const Rect& area, const ResultRow& row, bool magic_compat,
                    NMBudget& budget);

/// DBMergeNMTiles0 with mergeOnce = FALSE.
void merge_nm_tiles(TilePlane& plane, const Rect& area);

/// TiNMSplitY / TiNMSplitX (no undo); `dir` 1 keeps the new tile on top/right.
void nm_split_y(TilePlane& plane, Tile*& oldtile, Tile*& newtile, Coord y, int dir);
void nm_split_x(TilePlane& plane, Tile*& oldtile, Tile*& newtile, Coord x, int dir);
Tile* nm_merge_right(TilePlane& plane, Tile* tile);
Tile* nm_merge_left(TilePlane& plane, Tile* tile);

/// DBSrPaintArea: visits tiles overlapping `area` whose type (either side
/// for split tiles, with Magic's outside-of-triangle test) is in `mask`.
/// The visitor gets the tile and 0, kDiagonalBit or kDiagonalBit|kSideBit.
/// Return true from the visitor to stop. Returns true when stopped.
bool search_area(TilePlane& plane, const Rect& area, const tech::TypeMask& mask,
                 TileFn visit);

/// The first side of split tile `tp` that search_area() over `rect` with
/// every type in the mask reports (DBSrPaintArea's outside-of-triangle
/// test): kDiagonalBit (left) or kDiagonalBit|kSideBit (right) in `dinfo`;
/// false when it reports neither.
bool first_split_side(Tile* tp, const Rect& rect, Body& dinfo);

/// DBSrPaintNMArea: like search_area but restricted to the triangle
/// described by `exact` (falls back to search_area when not diagonal).
bool search_nm_area(TilePlane& plane, Body exact, const Rect& area, const tech::TypeMask& mask,
                    TileFn visit);

}  // namespace hefesto::db::detail

namespace hefesto::db {

/// The state behind db::Plane (here so that StitchEditor reaches it).
struct Plane::Impl {
  detail::TilePlane tiles;
};

}  // namespace hefesto::db
