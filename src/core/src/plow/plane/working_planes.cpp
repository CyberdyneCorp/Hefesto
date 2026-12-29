// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// plow::WorkingPlanes: loading the edit cell into the canonical frame, the
// trail/lead coordinates and Magic's plowMoveEdge (capability plow,
// "Working representation and final geometry"; design D7).
//
// Ported from Magic VLSI 8.3.694 plow/PlowMain.c:1832-2042 (plowMoveEdge,
// plowSplitY, plowMergeTop, plowMergeBottom) and plow/PlowMain.c:680-720
// (the yank of plowPropagateRect), Copyright (C) 1985, 1990 Regents of the
// University of California (see THIRD_PARTY_NOTICES.md).
//
// Owner: PLANE (openspec/changes/m12-plowing design D3).

#include "hefesto/plow/plane/working_planes.hpp"

#include <algorithm>

#include "hefesto/db/cell.hpp"
#include "hefesto/db/plane_stitch.hpp"

namespace hefesto::plow {

namespace {

using db::Stitch;
using db::StitchEditor;
using db::StitchTile;

db::Rect clip(const db::Rect& r, const db::Rect& to) noexcept {
  return db::Rect{std::max(r.x0, to.x0), std::max(r.y0, to.y0), std::min(r.x1, to.x1), std::min(r.y1, to.y1)};
}

db::PaintRow paint_wins(tech::TileType type) {
  db::PaintRow row{};
  row.fill(type);
  return row;
}

/// The plane-side helpers of plowMoveEdge over one working plane: TRAILING,
/// LEADING, plowSplitY, plowMergeTop and plowMergeBottom.
class EdgeMover {
 public:
  explicit EdgeMover(db::Plane& plane) : ed_(plane) {}

  [[nodiscard]] StitchTile at(db::Point p) const noexcept { return ed_.tile_at(p); }
  [[nodiscard]] StitchTile tr(StitchTile t) const noexcept { return ed_.stitch(t, Stitch::tr); }
  [[nodiscard]] StitchTile rt(StitchTile t) const noexcept { return ed_.stitch(t, Stitch::rt); }
  [[nodiscard]] StitchTile lb(StitchTile t) const noexcept { return ed_.stitch(t, Stitch::lb); }
  [[nodiscard]] StitchTile bl(StitchTile t) const noexcept { return ed_.stitch(t, Stitch::bl); }
  [[nodiscard]] db::Coord bottom(StitchTile t) const noexcept { return ed_.area(t).y0; }
  [[nodiscard]] db::Coord top(StitchTile t) const noexcept { return ed_.area(t).y1; }

  [[nodiscard]] db::Coord trail(StitchTile t) const noexcept {
    const std::uintptr_t c = ed_.client(t);
    return c == db::kClientDefault ? ed_.area(t).x0 : static_cast<db::Coord>(static_cast<std::intptr_t>(c));
  }
  [[nodiscard]] db::Coord lead(StitchTile t) const noexcept { return trail(tr(t)); }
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

  StitchEditor ed_;
};

/// The top-right tile of the edge after the top tiles were clipped
/// (the first step of plowMoveEdge).
StitchTile clip_top(EdgeMover& m, const Edge& e) {
  StitchTile tp = m.at(db::Point{e.x - 1, e.ytop - 1});
  if (!tp) {
    return tp;
  }
  if (m.lead(tp) < e.newx) {
    if (m.top(tp) > e.ytop) {
      (void)m.split_y(tp, e.ytop);  // tp is the bottom part
    }
    tp = m.tr(tp);
    if (m.top(tp) > e.ytop) {
      (void)m.split_y(tp, e.ytop);
    }
    return tp;
  }
  for (tp = m.tr(tp); tp && m.bottom(tp) >= e.ytop; tp = m.lb(tp)) {
  }
  return tp;
}

/// The bottom-right tile `tp`: clipped or merged, its trail updated; returns
/// the bottom-left tile.
StitchTile move_bottom(EdgeMover& m, StitchTile& tp, const Edge& e) {
  StitchTile left;
  if (m.trail(tp) < e.newx) {
    if (m.bottom(tp) < e.ybot) {
      tp = m.split_y(tp, e.ybot);  // clip; no merging needed
      m.set_trail(tp, e.newx);
      left = m.bl(tp);
    } else {
      left = m.bl(tp);
      m.set_trail(tp, e.newx);
      m.merge_bottom(tp);
    }
    if (m.bottom(left) < e.ybot) {
      left = m.split_y(left, e.ybot);  // left is the upper part
    } else {
      m.merge_bottom(left);
    }
    return left;
  }
  for (left = m.bl(tp); left && m.top(left) <= e.ybot; left = m.rt(left)) {
  }
  return left;
}

}  // namespace

WorkingPlanes::WorkingPlanes(const db::CellDef& def, std::size_t plane_count, PlowDirection direction,
                             const db::Rect& needed, db::Coord halo)
    : direction_(direction), to_canonical_(to_canonical(direction)) {
  cell_bbox_ = db::apply(to_canonical_, def.bbox());
  loaded_ = clip(db::expand(db::include(cell_bbox_, needed), halo), db::whole_plane());
  planes_.resize(std::min(plane_count, def.plane_count()));
  load_paint(def);
  load_uses(def);
}

WorkingPlanes::~WorkingPlanes() = default;
WorkingPlanes::WorkingPlanes(WorkingPlanes&&) noexcept = default;
WorkingPlanes& WorkingPlanes::operator=(WorkingPlanes&&) noexcept = default;

void WorkingPlanes::load_paint(const db::CellDef& def) {
  // DBCellCopyPaint of the yank: every paint plane's tiles (no space)
  // clipped to the loaded area and transformed.
  const db::Rect source = db::apply(db::invert(to_canonical_), loaded_);
  tech::TypeMask types = tech::TypeMask::all();
  types.clear_type(tech::kSpace);
  for (std::size_t p = tech::kFirstUserPlane; p < planes_.size(); ++p) {
    db::Plane& target = planes_[p];
    def.plane(static_cast<tech::PlaneId>(p)).enumerate(source, types, [&](const db::TileView& t) {
      if (t.split) {
        has_split_ = true;  // Q-LEGACY-50: refused by the engine
        return true;
      }
      const db::Rect area = db::apply(to_canonical_, clip(t.area, source));
      (void)target.paint(area, paint_wins(t.type), db::PaintMerge::none);
      return true;
    });
  }
}

void WorkingPlanes::load_uses(const db::CellDef& def) {
  const auto& uses = def.uses();
  for (std::size_t i = 0; i < uses.size(); ++i) {
    const db::CellUse& use = *uses[i];
    uses_.push_back(WorkingUse{i, use.id, db::apply(to_canonical_, use.bbox), use.locked});
  }
}

db::Coord WorkingPlanes::trail_at(tech::PlaneId plane, db::Point p) {
  const EdgeMover m(planes_.at(plane));
  return m.trail(m.at(p));
}

db::Coord WorkingPlanes::lead_at(tech::PlaneId plane, db::Point p) {
  const EdgeMover m(planes_.at(plane));
  return m.lead(m.at(p));
}

void WorkingPlanes::move_edge(const Edge& e) {
  if (e.plane >= planes_.size() || e.plane < tech::kFirstUserPlane) {
    return;
  }
  EdgeMover m(planes_[e.plane]);
  StitchTile tp = clip_top(m, e);
  if (!tp) {
    return;
  }
  // Walk down the right-hand side, updating trails and merging each tile
  // with its upper neighbour; stop one short of the last tile.
  for (; m.bottom(tp) > e.ybot; tp = m.lb(tp)) {
    if (m.trail(tp) < e.newx) {
      m.set_trail(tp, e.newx);
    }
    m.merge_top(tp);
  }
  const StitchTile left = move_bottom(m, tp, e);
  m.merge_top(tp);
  // Walk up the left-hand side, merging each tile with its lower neighbour.
  for (tp = m.rt(left); tp && m.bottom(tp) < e.ytop; tp = m.rt(tp)) {
    m.merge_bottom(tp);
  }
  if (tp && m.bottom(tp) == e.ytop) {
    m.merge_bottom(tp);
  }
}

std::vector<FinalRect> WorkingPlanes::final_geometry(tech::PlaneId plane) {
  std::vector<FinalRect> out;
  db::Plane& p = planes_.at(plane);
  const EdgeMover m(p);
  tech::TypeMask types = tech::TypeMask::all();
  types.clear_type(tech::kSpace);
  p.enumerate(loaded_, types, [&](const db::TileView& t) {
    const StitchTile tile = StitchEditor::handle(t);
    out.push_back(FinalRect{t.type, db::Rect{m.trail(tile), t.area.y0, m.lead(tile), t.area.y1}});
    return true;
  });
  return out;
}

}  // namespace hefesto::plow
