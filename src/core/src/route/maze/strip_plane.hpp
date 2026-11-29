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
// canonical order of the stored plane (Q-LEGACY-92 replicate).
// (Magic ref: mzrouter/mzInternal.h:140-182, database/DBpaint.c
// DBPaintPlane / DBPaintPlaneVert, tiles/tile.h TR/RT/BL/LB)
//
// Owner: MZ.

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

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

/// Bounds-plane labels (TT_INBOUNDS, TT_GENBLOCK); kFree = not generated.
inline constexpr tech::TileType kInBounds = 1;
inline constexpr tech::TileType kGenBlock = 2;

/// Estimate-plane labels (TT_EST_SUBCELL < TT_EST_FENCE < TT_EST_DEST).
inline constexpr tech::TileType kEstSubcell = 1;
inline constexpr tech::TileType kEstFence = 2;
inline constexpr tech::TileType kEstDest = 3;

/// Hint-plane label (magnet, fence or rotate paint).
inline constexpr tech::TileType kHint = 1;

/// A tile in original coordinates.
struct StripTile {
  db::Rect r;
  tech::TileType type = kFree;
};

/// The paint row "max(paint, have)" (mzBlockPaintTbl, mzEstimatePaintTbl).
[[nodiscard]] db::PaintRow max_row(tech::TileType paint);
/// The row of the bounds plane (mzBoundsPaintTbl).
[[nodiscard]] db::PaintRow bounds_row(tech::TileType paint);
/// The row that erases (paints space).
[[nodiscard]] db::PaintRow erase_row();

class StripPlane {
 public:
  explicit StripPlane(bool vertical_strips = false) : vertical_(vertical_strips) {}

  /// Paints `row` over `area` (original coordinates), clipped to the usable
  /// plane; an area without extent does nothing (Magic's GEO_RECTNULL test).
  void paint(const db::Rect& area, const db::PaintRow& row);

  /// The tile holding the unit square at `p` (TiSrPoint).
  [[nodiscard]] StripTile at(db::Point p) const;
  [[nodiscard]] tech::TileType type_at(db::Point p) const { return at(p).type; }

  /// The tiles of `types` overlapping `area`, in the stored plane's canonical
  /// enumeration order. Return false from `visit` to stop.
  void enumerate(const db::Rect& area, const tech::TypeMask& types,
                 util::FunctionRef<bool(const StripTile&)> visit) const;

  /// The tiles across side `side` (original orientation) of the tile
  /// holding `inside`, along the whole side, in increasing y (left/right)
  /// or x (bottom/top).
  void neighbors(db::Point inside, db::Side side, std::vector<StripTile>& out) const;

  /// Bounding box of the non-free tiles (DBBoundPlane); a null Rect when none.
  [[nodiscard]] db::Rect bounding_box() const;

  [[nodiscard]] bool vertical() const noexcept { return vertical_; }
  [[nodiscard]] std::size_t tile_count() const { return plane_.tile_count(); }
  /// Painting since the last call (for the memory account).
  [[nodiscard]] bool take_changed() noexcept {
    const bool c = changed_;
    changed_ = false;
    return c;
  }

 private:
  [[nodiscard]] db::Rect stored(const db::Rect& r) const noexcept;
  [[nodiscard]] db::Point stored(db::Point p) const noexcept;
  [[nodiscard]] StripTile view(const db::TileView& t) const noexcept;

  bool vertical_;
  bool changed_ = true;
  db::Plane plane_;
};

}  // namespace hefesto::route::maze::detail
