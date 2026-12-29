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
#include "hefesto/plow/plane/tiles.hpp"

namespace hefesto::plow {

namespace {


db::Rect clip(const db::Rect& r, const db::Rect& to) noexcept {
  return db::Rect{std::max(r.x0, to.x0), std::max(r.y0, to.y0), std::min(r.x1, to.x1), std::min(r.y1, to.y1)};
}

db::PaintRow paint_wins(tech::TileType type) {
  db::PaintRow row{};
  row.fill(type);
  return row;
}

/// The top-right tile of the edge after the top tiles were clipped
/// (the first step of plowMoveEdge).
StitchTile clip_top(PlaneTiles& m, const Edge& e) {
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
StitchTile move_bottom(PlaneTiles& m, StitchTile& tp, const Edge& e) {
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
  const PlaneTiles m(planes_.at(plane));
  return m.trail(m.at(p));
}

db::Coord WorkingPlanes::lead_at(tech::PlaneId plane, db::Point p) {
  const PlaneTiles m(planes_.at(plane));
  return m.lead(m.at(p));
}

void WorkingPlanes::move_edge(const Edge& e) {
  if (e.plane >= planes_.size() || e.plane < tech::kFirstUserPlane) {
    return;
  }
  PlaneTiles m(planes_[e.plane]);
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
  const PlaneTiles m(p);
  tech::TypeMask types = tech::TypeMask::all();
  types.clear_type(tech::kSpace);
  p.enumerate(loaded_, types, [&](const db::TileView& t) {
    const StitchTile tile = PlaneTiles::handle(t);
    out.push_back(FinalRect{t.type, db::Rect{m.trail(tile), t.area.y0, m.lead(tile), t.area.y1}});
    return true;
  });
  return out;
}

}  // namespace hefesto::plow
