// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The shadow searches and atomizing (capability plow, "Shadow search and
// atomize primitives"; m12-plowing tasks.md 6.1). Magic's recursive walks
// plowShadowRHS and plowShadowLHS become an explicit stack of frames: a
// frame is one call (the tile whose side is walked, the clipped bottom or
// top, the side's x) and its position in the walk; a frame is advanced
// before its child is pushed, which is the order the recursion visits the
// tiles because the plane does not change during a search.
//
// Ported from Magic VLSI 8.3.694 plow/PlowSearch.c:166-734 (plowSrShadow,
// plowShadowRHS, plowSrShadowInitial, plowShadowInitialRHS,
// plowSrShadowBack, plowShadowLHS, plowAtomize), Copyright (C) 1985, 1990
// Regents of the University of California (see THIRD_PARTY_NOTICES.md).
//
// Owner: ENGINE (openspec/changes/m12-plowing design D3).

#include <algorithm>
#include <vector>

#include "hefesto/plow/rules/search.hpp"

namespace hefesto::plow {

namespace {

Edge search_edge(tech::PlaneId plane) {
  Edge e;
  e.plane = plane;
  return e;
}

/// One call of plowShadowRHS: the tile `left` whose right side is walked
/// from the top (`r`, the tile being visited), the bottom of `left`
/// clipped to the area, and the x of the walked side.
struct RhsFrame {
  StitchTile left;
  StitchTile r;
  db::Coord bottom_left = 0;
  db::Coord x = 0;
  bool initial = false;  // plowShadowInitialRHS (only the outermost call)
};

/// plowSrShadow and plowSrShadowInitial.
class ForwardShadow {
 public:
  ForwardShadow(WorkingPlanes& planes, tech::PlaneId plane, const db::Rect& area, const tech::TypeMask& ok,
                EdgeVisitor visit)
      : t_(planes.plane(plane)), area_(area), ok_(ok), visit_(visit), edge_(search_edge(plane)) {}

  bool run(bool initial) {
    edge_.ytop = area_.y1;
    db::Point p{area_.x0, area_.y1 - 1};
    while (p.y >= area_.y0) {
      const StitchTile tp = t_.at(p);
      if (!tp) {
        return false;
      }
      p.y = t_.bottom(tp) - 1;
      const db::Coord bottom = std::max(t_.bottom(tp), area_.y0);
      if (t_.right(tp) >= area_.x1) {
        edge_.ytop = bottom;
      } else if (walk(tp, bottom, initial)) {
        return true;
      }
    }
    return false;
  }

 private:
  bool walk(StitchTile tp, db::Coord bottom_left, bool initial) {
    push(tp, bottom_left, initial);
    while (!stack_.empty()) {
      if (step()) {
        stack_.clear();
        return true;
      }
    }
    return false;
  }

  void push(StitchTile tp, db::Coord bottom_left, bool initial) {
    const StitchTile r = t_.tr(tp);
    if (r) {
      stack_.push_back(RhsFrame{tp, r, bottom_left, t_.left(r), initial});
    }
  }

  [[nodiscard]] bool reports(const RhsFrame& f) const noexcept {
    if (!f.initial) {
      return !t_.in(f.r, ok_);
    }
    return t_.type(f.left) != t_.type(f.r) && (!t_.in(f.r, ok_) || !t_.in(f.left, ok_));
  }

  /// One pass of plowShadowRHS's do-while loop for the top frame.
  bool step() {
    const RhsFrame f = stack_.back();
    const db::Coord bottom = std::max(f.bottom_left, t_.bottom(f.r));
    bool descend = false;
    if (bottom < edge_.ytop) {
      if (reports(f)) {
        edge_.ltype = t_.type(f.left);
        edge_.rtype = t_.type(f.r);
        edge_.x = f.x;
        edge_.newx = t_.trail(f.r);
        edge_.ybot = bottom;
        if (visit_(edge_)) {
          return true;
        }
        edge_.ytop = edge_.ybot;
      } else if (t_.right(f.r) >= area_.x1) {
        edge_.ytop = bottom;
      } else {
        descend = true;
      }
    }
    const StitchTile next = t_.lb(f.r);
    if (next && t_.top(next) > f.bottom_left) {
      stack_.back().r = next;
    } else {
      stack_.pop_back();
    }
    if (descend) {
      push(f.r, bottom, false);
    }
    return false;
  }

  PlaneTiles t_;
  db::Rect area_;
  const tech::TypeMask& ok_;
  EdgeVisitor visit_;
  Edge edge_;
  std::vector<RhsFrame> stack_;
};

/// One call of plowShadowLHS: the tile `right` whose left side is walked
/// from the bottom (`l`, the tile being visited), the top of `right`
/// clipped to the area, and the x of the walked side.
struct LhsFrame {
  StitchTile right;
  StitchTile l;
  db::Coord top_right = 0;
  db::Coord x = 0;
};

/// plowSrShadowBack.
class BackwardShadow {
 public:
  BackwardShadow(WorkingPlanes& planes, tech::PlaneId plane, const db::Rect& area, const tech::TypeMask& ok,
                 EdgeVisitor visit)
      : t_(planes.plane(plane)), area_(area), ok_(ok), visit_(visit), edge_(search_edge(plane)) {}

  bool run() {
    edge_.ybot = area_.y0;
    db::Point p{area_.x1 - 1, area_.y0};
    while (p.y < area_.y1) {
      const StitchTile tp = t_.at(p);
      if (!tp) {
        return false;
      }
      p.y = t_.top(tp);
      const db::Coord top = std::min(t_.top(tp), area_.y1);
      if (t_.left(tp) <= area_.x0) {
        edge_.ybot = top;
      } else if (walk(tp, top)) {
        return true;
      }
    }
    return false;
  }

 private:
  bool walk(StitchTile tp, db::Coord top_right) {
    push(tp, top_right);
    while (!stack_.empty()) {
      if (step()) {
        stack_.clear();
        return true;
      }
    }
    return false;
  }

  void push(StitchTile tp, db::Coord top_right) {
    const StitchTile l = t_.bl(tp);
    if (l) {
      stack_.push_back(LhsFrame{tp, l, top_right, t_.right(l)});
    }
  }

  /// One pass of plowShadowLHS's do-while loop for the top frame.
  bool step() {
    const LhsFrame f = stack_.back();
    const db::Coord top = std::min(f.top_right, t_.top(f.l));
    bool descend = false;
    if (top > edge_.ybot) {
      if (!t_.in(f.l, ok_)) {
        edge_.ltype = t_.type(f.l);
        edge_.rtype = t_.type(f.right);
        edge_.x = f.x;
        edge_.newx = t_.trail(f.right);
        edge_.ytop = top;
        if (visit_(edge_)) {
          return true;
        }
        edge_.ybot = edge_.ytop;
      } else if (t_.left(f.l) <= area_.x0) {
        edge_.ybot = top;
      } else {
        descend = true;
      }
    }
    const StitchTile next = t_.rt(f.l);
    if (next && t_.bottom(next) < f.top_right) {
      stack_.back().l = next;
    } else {
      stack_.pop_back();
    }
    if (descend) {
      push(f.l, top);
    }
    return false;
  }

  PlaneTiles t_;
  db::Rect area_;
  const tech::TypeMask& ok_;
  EdgeVisitor visit_;
  Edge edge_;
  std::vector<LhsFrame> stack_;
};

/// The left neighbours of `r` over [edge.ybot, ytop), bottom to top (the
/// inner loop of plowAtomize).
bool atomize_left_side(const PlaneTiles& t, StitchTile r, db::Coord ytop, Edge& edge, EdgeVisitor visit) {
  for (StitchTile l = t.bl(r); l && t.bottom(l) < ytop; l = t.rt(l)) {
    if (t.top(l) > edge.ybot) {
      edge.ytop = std::min(ytop, t.top(l));
      edge.ltype = t.type(l);
      if (visit(edge)) {
        return true;
      }
      edge.ybot = edge.ytop;
    }
  }
  return false;
}

}  // namespace

bool shadow(WorkingPlanes& planes, tech::PlaneId plane, const db::Rect& area, const tech::TypeMask& ok,
            EdgeVisitor visit) {
  return ForwardShadow(planes, plane, area, ok, visit).run(false);
}

bool shadow_initial(WorkingPlanes& planes, tech::PlaneId plane, const db::Rect& area, const tech::TypeMask& ok,
                    EdgeVisitor visit) {
  return ForwardShadow(planes, plane, area, ok, visit).run(true);
}

bool shadow_back(WorkingPlanes& planes, tech::PlaneId plane, const db::Rect& area, const tech::TypeMask& ok,
                 EdgeVisitor visit) {
  return BackwardShadow(planes, plane, area, ok, visit).run();
}

bool atomize(WorkingPlanes& planes, tech::PlaneId plane, const db::Rect& rect, EdgeVisitor visit) {
  const PlaneTiles t(planes.plane(plane));
  Edge edge = search_edge(plane);
  edge.x = rect.x0;
  edge.newx = rect.x1;
  db::Coord ytop = rect.y1;
  for (StitchTile r = t.at(db::Point{rect.x0, rect.y1 - 1}); r && t.top(r) > rect.y0; r = t.lb(r)) {
    if (t.trail(r) < rect.x1) {
      edge.rtype = t.type(r);
      edge.ybot = std::max(t.bottom(r), rect.y0);
      if (atomize_left_side(t, r, ytop, edge, visit)) {
        return true;
      }
    }
    ytop = t.bottom(r);
  }
  return false;
}

}  // namespace hefesto::plow
