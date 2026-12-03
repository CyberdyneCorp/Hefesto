// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The maze engine's private label planes (capability router-maze
// "Blockage model", "Lazy blockage generation"; design D11): a
// corner-stitched db::Plane with a private tile-type table (the labels
// below), in maximal-horizontal-strip form (Magic's DBPaintPlane) or
// maximal-vertical-strip form (DBPaintPlaneVert). The vertical form is the
// horizontal form of the transposed geometry (x and y swapped), which has
// exactly the maximal vertical strips as tiles; callers only ever see
// original coordinates. Tile enumeration is layout-geometry-model's
// canonical order of the stored plane (Q-LEGACY-92 replicate); the engine
// enumerates only horizontal-strip planes where the order decides a
// result.
//
// Points outside the plane's tiles answer Magic's boundary tiles (body -1,
// a type no label equals), so the stitch walks of the extenders stop at
// the plane edge as Magic's do.
// (Magic ref: mzrouter/mzInternal.h:140-182, database/DBpaint.c
// DBPaintPlane / DBPaintPlaneVert, tiles/tile.c TiNewPlane, tiles/tile.h
// TR/RT/BL/LB and NEXT_TILE_*)
//
// Owner: MZ.

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "hefesto/db/geometry.hpp"
#include "hefesto/db/plane.hpp"
#include "hefesto/tech/types.hpp"
#include "hefesto/util/function_ref.hpp"

namespace hefesto::route::maze::detail {

/// Blockage labels in increasing priority (TT_SAMENODE .. TT_BLOCKED);
/// painting L over P gives max(L, P).
enum Label : tech::TileType {
  kFree = 0,
  kSameNode = 1,
  kSameNodeBlock = 2,
  kAboveUdWalk = 3,
  kBelowUdWalk = 4,
  kAboveLrWalk = 5,
  kBelowLrWalk = 6,
  kLeftWalk = 7,
  kRightWalk = 8,
  kTopWalk = 9,
  kBottomWalk = 10,
  kDestArea = 11,
  kBlocked = 12,
};

/// The type of Magic's boundary tiles (TiGetType of body -1).
inline constexpr tech::TileType kBoundary = 0x3fff;

/// Bounds-plane labels (TT_INBOUNDS, TT_GENBLOCK); kFree = not generated.
inline constexpr tech::TileType kInBounds = 1;
inline constexpr tech::TileType kGenBlock = 2;

/// Estimate-plane labels (TT_EST_SUBCELL < TT_EST_FENCE < TT_EST_DEST).
inline constexpr tech::TileType kEstSubcell = 1;
inline constexpr tech::TileType kEstFence = 2;
inline constexpr tech::TileType kEstDest = 3;

/// Hint-plane label (magnet, fence or rotate paint).
inline constexpr tech::TileType kHint = 1;

/// GEOCLIP: `r` clipped to `by` (the result may be inverted).
[[nodiscard]] constexpr db::Rect clip(const db::Rect& r, const db::Rect& by) noexcept {
  return db::Rect{std::max(r.x0, by.x0), std::max(r.y0, by.y0), std::min(r.x1, by.x1), std::min(r.y1, by.y1)};
}

/// A tile in original coordinates.
struct StripTile {
  db::Rect r;
  tech::TileType type = kFree;
};

/// The last few tiles the point lookups of a plane found (stored
/// coordinates): a lookup inside one of them needs no stitch walk, and any
/// other starts its walk from the latest (Magic's hint tile). The views
/// are valid until the plane next changes; clear() then.
class RecentTiles {
 public:
  static constexpr std::size_t kSize = 4;

  /// A remembered tile holding the unit square at `s`, or null.
  [[nodiscard]] const db::TileView* holding(db::Point s) const noexcept {
    for (std::size_t i = 0; i < count_; ++i) {
      const db::Rect& r = tiles_[i].area;
      if (r.x0 <= s.x && s.x < r.x1 && r.y0 <= s.y && s.y < r.y1) {
        return &tiles_[i];
      }
    }
    return nullptr;
  }
  /// The tile found last, or null.
  [[nodiscard]] const db::TileView* latest() const noexcept { return count_ == 0 ? nullptr : &tiles_[latest_]; }
  const db::TileView& remember(const db::TileView& t) noexcept {
    latest_ = count_ < kSize ? count_++ : (latest_ + 1) % kSize;
    tiles_[latest_] = t;
    return tiles_[latest_];
  }
  void clear() noexcept { count_ = 0; }

 private:
  std::array<db::TileView, kSize> tiles_{};
  std::size_t count_ = 0;
  std::size_t latest_ = 0;
};

/// The paint row "max(paint, have)", painting space erases
/// (mzBlockPaintTbl, mzEstimatePaintTbl); built once per label.
[[nodiscard]] const db::PaintRow& max_row(tech::TileType paint);
/// The row of the bounds plane (mzBoundsPaintTbl).
[[nodiscard]] db::PaintRow bounds_row(tech::TileType paint);

class StripPlane {
 public:
  explicit StripPlane(bool vertical_strips = false) : vertical_(vertical_strips) {}

  /// A deep copy (the walled-in destination check generates blockage on
  /// a copy of the planes); the visit counter starts at zero.
  /// The copy starts without remembered tiles (they are the source's).
  StripPlane(const StripPlane& other) : vertical_(other.vertical_), plane_(other.plane_.clone()), tiles_(other.tiles_) {}
  StripPlane& operator=(const StripPlane& other) {
    if (this != &other) {
      vertical_ = other.vertical_;
      plane_ = other.plane_.clone();
      tiles_ = other.tiles_;
      visited_ = 0;
      recent_.clear();
    }
    return *this;
  }
  /// A move keeps the remembered tiles (they move with the plane) and
  /// clears the source's.
  StripPlane(StripPlane&& other) noexcept
      : vertical_(other.vertical_),
        plane_(std::move(other.plane_)),
        tiles_(other.tiles_),
        visited_(other.visited_),
        recent_(std::exchange(other.recent_, RecentTiles{})) {}
  StripPlane& operator=(StripPlane&& other) noexcept {
    if (this != &other) {
      vertical_ = other.vertical_;
      plane_ = std::move(other.plane_);
      tiles_ = other.tiles_;
      visited_ = other.visited_;
      recent_ = std::exchange(other.recent_, RecentTiles{});
    }
    return *this;
  }
  ~StripPlane() = default;

  /// Paints `row` over `area` (original coordinates), clipped to the usable
  /// plane; an area without extent does nothing (DBPaintPlane's test). A
  /// paint that changes no tile type under `area` leaves the plane as it
  /// is: the maximal-strip decomposition depends only on the geometry
  /// ("Canonical maximal-horizontal-strip decomposition"), so the paint
  /// itself is skipped.
  void paint(const db::Rect& area, const db::PaintRow& row);

  /// The tile holding the unit square at `p` (TiSrPoint), or a boundary
  /// tile beyond the plane. A tile a recent lookup found answers at once
  /// when it holds `p`; otherwise the point location walks the stitches
  /// from the latest one (Magic's hint tile). The result never depends on
  /// them (the label planes hold no split tiles).
  [[nodiscard]] StripTile at(db::Point p) const {
    const db::Point s = stored(p);
    // Points beyond the usable plane are answered (or clamped) by locate().
    const bool usable = s.x >= db::kPlaneMin && s.x < db::kPlaneMax && s.y >= db::kPlaneMin && s.y < db::kPlaneMax;
    const db::TileView* known = usable ? recent_.holding(s) : nullptr;
    return known != nullptr ? view(*known) : locate(s);
  }
  [[nodiscard]] tech::TileType type_at(db::Point p) const { return at(p).type; }

  // Corner stitches and the NEXT_TILE_* walks, geometrically.
  [[nodiscard]] StripTile tr(const StripTile& t) const { return at({t.r.x1, t.r.y1 - 1}); }
  [[nodiscard]] StripTile rt(const StripTile& t) const { return at({t.r.x1 - 1, t.r.y1}); }
  [[nodiscard]] StripTile bl(const StripTile& t) const { return at({t.r.x0 - 1, t.r.y0}); }
  [[nodiscard]] StripTile lb(const StripTile& t) const { return at({t.r.x0, t.r.y0 - 1}); }
  [[nodiscard]] StripTile next_right(const StripTile& t, db::Coord y) const { return at({t.r.x1, y}); }
  [[nodiscard]] StripTile next_left(const StripTile& t, db::Coord y) const { return at({t.r.x0 - 1, y}); }
  [[nodiscard]] StripTile next_up(const StripTile& t, db::Coord x) const { return at({x, t.r.y1}); }
  [[nodiscard]] StripTile next_down(const StripTile& t, db::Coord x) const { return at({x, t.r.y0 - 1}); }

  /// The tiles of `types` overlapping `area`, in the stored plane's
  /// canonical enumeration order. Return false from `visit` to stop.
  void enumerate(const db::Rect& area, const tech::TypeMask& types,
                 util::FunctionRef<bool(const StripTile&)> visit) const;

  /// Bounding box of the non-free tiles (DBBoundPlane); a null Rect when none.
  [[nodiscard]] db::Rect bounding_box() const;

  [[nodiscard]] bool vertical() const noexcept { return vertical_; }
  /// The number of tiles, kept up to date by paint() (constant time, for
  /// the search-memory account of every lazy blockage generation).
  [[nodiscard]] std::size_t tile_count() const noexcept { return tiles_; }
  /// The number of tiles counted over the whole plane (tests); the tiles
  /// it visits are added to visited_tiles().
  [[nodiscard]] std::size_t counted_tiles() const {
    const std::size_t n = plane_.tile_count();
    visited_ += n;
    return n;
  }
  /// The tiles visited to keep and check the count so far.
  [[nodiscard]] std::uint64_t visited_tiles() const noexcept { return visited_; }

 private:
  [[nodiscard]] db::Rect stored(const db::Rect& r) const noexcept {
    return vertical_ ? db::Rect{r.y0, r.x0, r.y1, r.x1} : r;
  }
  [[nodiscard]] db::Point stored(db::Point p) const noexcept { return vertical_ ? db::Point{p.y, p.x} : p; }
  [[nodiscard]] StripTile view(const db::TileView& t) const noexcept { return StripTile{stored(t.area), t.type}; }
  /// at() for a point no remembered tile holds (`s` in stored coordinates).
  [[nodiscard]] StripTile locate(db::Point s) const;

  [[nodiscard]] std::size_t tiles_near(const db::Rect& stored_area) const;

  bool vertical_;
  db::Plane plane_;
  std::size_t tiles_ = 1;  // a new plane is one space tile
  mutable std::uint64_t visited_ = 0;
  /// The tiles recent point lookups found; none after a paint that changed
  /// the plane.
  mutable RecentTiles recent_;
};

}  // namespace hefesto::route::maze::detail
