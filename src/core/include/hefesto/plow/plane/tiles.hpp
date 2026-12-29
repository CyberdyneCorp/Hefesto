// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Tile access on one plowing working plane (capability plow, "Working
// representation and final geometry"; openspec/changes/m12-plowing design
// D7, D8): the corner stitches, the original coordinates, the exact type,
// TRAILING and LEADING, and the splits and merges of plowMoveEdge. The
// search primitives (plow/rules) and the edge mover (plow/plane) walk the
// working planes through it, as Magic's plow code walks plowYankDef.
//
// Every walk that could leave the plane checks for an empty handle (the
// stitch beyond a boundary tile): Magic would read past its sentinels
// there, Hefesto stops the walk instead (both magic-compat modes).
//
// Ported from Magic VLSI 8.3.694 plow/plowInt.h:160-170 (TRAILING,
// LEADING, plowSetTrailing) and plow/PlowMain.c:1832-2042 (plowSplitY,
// plowMergeTop, plowMergeBottom), Copyright (C) 1985, 1990 Regents of the
// University of California (see THIRD_PARTY_NOTICES.md).
//
// Owner: PLANE (openspec/changes/m12-plowing design D3).

#pragma once

#include <cstdint>

#include "hefesto/db/geometry.hpp"
#include "hefesto/db/plane.hpp"
#include "hefesto/db/plane_stitch.hpp"
#include "hefesto/tech/types.hpp"

namespace hefesto::plow {

using db::StitchTile;

class PlaneTiles {
 public:
  explicit PlaneTiles(db::Plane& plane) : ed_(plane) {}

  /// GOTOPOINT: the tile holding the unit square at `p`; empty outside the
  /// usable plane.
  [[nodiscard]] StitchTile at(db::Point p) const noexcept { return ed_.tile_at(p); }

  [[nodiscard]] StitchTile tr(StitchTile t) const noexcept { return ed_.stitch(t, db::Stitch::tr); }
  [[nodiscard]] StitchTile rt(StitchTile t) const noexcept { return ed_.stitch(t, db::Stitch::rt); }
  [[nodiscard]] StitchTile lb(StitchTile t) const noexcept { return ed_.stitch(t, db::Stitch::lb); }
  [[nodiscard]] StitchTile bl(StitchTile t) const noexcept { return ed_.stitch(t, db::Stitch::bl); }

  [[nodiscard]] db::Rect area(StitchTile t) const noexcept { return ed_.area(t); }
  [[nodiscard]] db::Coord left(StitchTile t) const noexcept { return ed_.area(t).x0; }
  [[nodiscard]] db::Coord right(StitchTile t) const noexcept { return ed_.area(t).x1; }
  [[nodiscard]] db::Coord bottom(StitchTile t) const noexcept { return ed_.area(t).y0; }
  [[nodiscard]] db::Coord top(StitchTile t) const noexcept { return ed_.area(t).y1; }

  /// TiGetTypeExact. A boundary tile's type (0x3fff) is in no type mask.
  [[nodiscard]] tech::TileType type(StitchTile t) const noexcept { return ed_.type(t); }
  /// Whether `t` is of a type in `mask` (TTMaskHasType of TiGetTypeExact).
  [[nodiscard]] bool in(StitchTile t, const tech::TypeMask& mask) const noexcept { return mask.test(type(t)); }

  /// TRAILING: the final left coordinate (LEFT while unset).
  [[nodiscard]] db::Coord trail(StitchTile t) const noexcept {
    const std::uintptr_t c = ed_.client(t);
    return c == db::kClientDefault ? left(t) : static_cast<db::Coord>(static_cast<std::intptr_t>(c));
  }
  /// LEADING: TRAILING of the tile at the top-right corner.
  [[nodiscard]] db::Coord lead(StitchTile t) const noexcept { return trail(tr(t)); }
  /// plowSetTrailing.
  void set_trail(StitchTile t, db::Coord x) noexcept {
    ed_.set_client(t, static_cast<std::uintptr_t>(static_cast<std::intptr_t>(x)));
  }

  /// plowSplitY: the new top part takes the body and the trail of `t`.
  StitchTile split_y(StitchTile t, db::Coord y) {
    const StitchTile upper = ed_.split_y(t, y);
    if (upper) {
      ed_.set_client(upper, ed_.client(t));
      ed_.set_type(upper, ed_.type(t));
    }
    return upper;
  }

  /// plowMergeTop / plowMergeBottom: TiJoinY1 when type, left, right,
  /// lead and trail agree.
  void merge_top(StitchTile t) { merge(t, rt(t)); }
  void merge_bottom(StitchTile t) { merge(t, lb(t)); }

  /// The handle of a view the plane reported since its last change.
  [[nodiscard]] static StitchTile handle(const db::TileView& v) noexcept { return db::StitchEditor::handle(v); }

 private:
  void merge(StitchTile keep, StitchTile other) {
    if (!keep || !other || ed_.boundary(other) || ed_.type(keep) != ed_.type(other)) {
      return;
    }
    const db::Rect a = ed_.area(keep);
    const db::Rect b = ed_.area(other);
    if (a.x0 == b.x0 && a.x1 == b.x1 && lead(keep) == lead(other) && trail(keep) == trail(other)) {
      (void)ed_.join_y(keep, other);
    }
  }

  db::StitchEditor ed_;
};

}  // namespace hefesto::plow
