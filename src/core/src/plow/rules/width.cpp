// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Real width (capability plow, "Real width"; m12-plowing tasks.md 6.3).
// The arithmetic is done in 64 bits and clamped to the plane, so a crafted
// layout spanning the whole plane cannot overflow (Magic's ints would);
// within the plane the results are Magic's.
//
// Ported from Magic VLSI 8.3.694 plow/PlowWidth.c:65-558 and
// plow/PlowMain.c:1745-1830, Copyright (C) 1985, 1990 Regents of the
// University of California (see THIRD_PARTY_NOTICES.md).
//
// Owner: ENGINE (openspec/changes/m12-plowing design D3).

#include "hefesto/plow/rules/width.hpp"

#include <algorithm>

#include "plow/rules/rules_util.hpp"

namespace hefesto::plow {

namespace {

/// The working rectangle of plowFindWidth (struct wclip), clipped forward
/// (rightward from the edge) or backward (leftward).
class WidthClip {
 public:
  WidthClip(const Edge& edge, bool backward, const db::Rect& start) : e_(edge), back_(backward), a_(start) {}

  [[nodiscard]] const db::Rect& area() const noexcept { return a_; }

  /// plowInitWidthFunc / plowInitWidthBackFunc.
  void first(const db::Rect& tile) noexcept {
    const Wide upper = back_ ? Wide{e_.x} - tile.x1 : Wide{tile.x0} - e_.x;
    a_.y1 = clamp_coord(std::max(Wide{e_.ybot} + upper, Wide{e_.ytop}));
    a_.y0 = clamp_coord(std::min(Wide{e_.ytop} - upper, Wide{e_.ybot}));
    set_far(tile);
  }

  /// plowWidthFunc / plowWidthBackFunc: clip `tile` out of the rectangle,
  /// keeping the whole edge.
  void clip(const db::Rect& tile) noexcept {
    const Wide xw = back_ ? Wide{a_.x1} - tile.x1 : Wide{tile.x0} - a_.x0;
    if (tile.y0 < e_.ytop && tile.y1 > e_.ybot) {
      clip_far(tile, xw);
    } else if (tile.y0 >= e_.ytop) {
      if (xw >= Wide{tile.y0} - a_.y0) {
        clip_far(tile, xw);
      } else {
        a_.y1 = tile.y0;
        clip_side();
      }
    } else if (xw >= Wide{a_.y1} - tile.y1) {
      clip_far(tile, xw);
    } else {
      a_.y0 = tile.y1;
      clip_side();
    }
  }

  [[nodiscard]] bool degenerate() const noexcept { return a_.x0 == a_.x1; }

  [[nodiscard]] db::Coord width() const noexcept { return clamp_coord(std::min(a_.width(), a_.height())); }

 private:
  void set_far(const db::Rect& tile) noexcept {
    if (back_) {
      a_.x0 = tile.x1;
    } else {
      a_.x1 = tile.x0;
    }
  }

  /// The far side moves to the tile, then `clipvert`.
  void clip_far(const db::Rect& tile, Wide xw) noexcept {
    set_far(tile);
    const Wide yt = std::min(Wide{e_.ybot} + xw, Wide{a_.y1});
    const Wide yb = std::max(Wide{e_.ytop} - xw, Wide{a_.y0});
    if (yt > e_.ytop) {
      a_.y1 = clamp_coord(yt);
    }
    if (yb < e_.ybot) {
      a_.y0 = clamp_coord(yb);
    }
  }

  /// `clipright`: the far side is brought in to keep the area no wider
  /// than it is tall.
  void clip_side() noexcept {
    const Wide yw = a_.height();
    if (yw < a_.width()) {
      if (back_) {
        a_.x0 = clamp_coord(Wide{a_.x1} - yw);
      } else {
        a_.x1 = clamp_coord(Wide{a_.x0} + yw);
      }
    }
  }

  const Edge& e_;
  bool back_;
  db::Rect a_;
};

WidthResult search_width(WorkingPlanes& planes, const Edge& edge, const tech::TypeMask& types, WidthClip clip) {
  const db::Plane& plane = planes.plane(edge.plane);
  const tech::TypeMask others = ~types;
  (void)plane.enumerate(clip.area(), others, [&](const db::TileView& t) {
    clip.first(t.area);
    return false;
  });
  // Clip out one offending tile per search until none is left.
  while (!plane.enumerate(clip.area(), others, [&](const db::TileView& t) {
    clip.clip(t.area);
    return false;
  })) {
    if (clip.degenerate()) {
      break;
    }
  }
  return WidthResult{clip.width(), clip.area()};
}

}  // namespace

WidthResult find_width(WorkingPlanes& planes, const Edge& edge, const tech::TypeMask& types, const db::Rect& bbox) {
  const db::Rect start{edge.x, edge.ybot, clamp_coord(Wide{bbox.x1} + 1), edge.ytop};
  return search_width(planes, edge, types, WidthClip(edge, false, start));
}

WidthResult find_width_back(WorkingPlanes& planes, const Edge& edge, const tech::TypeMask& types,
                            const db::Rect& bbox) {
  const db::Rect start{clamp_coord(Wide{bbox.x0} - 1), edge.ybot, edge.x, edge.ytop};
  return search_width(planes, edge, types, WidthClip(edge, true, start));
}

std::vector<PlowRule> real_width_rules(WorkingPlanes& planes, const PlowRuleTables& tables, const Edge& edge) {
  const std::vector<PlowRule>& bin = tables.width(edge.ltype, edge.rtype);
  std::vector<PlowRule> out;
  out.reserve(std::min(bin.size(), kMaxRealWidthRules));
  for (const PlowRule& rule : bin) {
    if (out.size() == kMaxRealWidthRules) {
      break;
    }
    PlowRule real = rule;
    real.dist = std::max(real.dist, find_width(planes, edge, rule.oktypes, planes.cell_bbox()).width);
    out.push_back(real);
  }
  return out;
}

}  // namespace hefesto::plow
