// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Outline tracing (capability plow, "Outline tracing primitive";
// m12-plowing tasks.md 6.2). The tile stack of Magic's plowSrOutline is a
// vector owned by each trace (Magic shares one stack between nested traces
// and separates them with a NULL marker; the contents each trace sees are
// the same). A trace stops when a walk would leave the plane, and after
// one whole revolution of a closed outline: Magic would go round forever
// there, but every rule's visitor stops within one revolution (each closed
// outline has a segment of every heading), so no plow result changes.
//
// Ported from Magic VLSI 8.3.694 plow/PlowSearch.c:60-164 (EXTENDOUTLINE,
// STACKOUTLINE) and :735-1317 (plowSrOutline, plowSrOutlineInit,
// plowSrOutlineNext), Copyright (C) 1985, 1990 Regents of the University
// of California (see THIRD_PARTY_NOTICES.md).
//
// Owner: ENGINE (openspec/changes/m12-plowing design D3).

#include <algorithm>
#include <optional>
#include <vector>

#include "hefesto/plow/rules/search.hpp"

namespace hefesto::plow {

namespace {

db::Rect point_rect(db::Point p) noexcept {
  return db::Rect{p.x, p.y, p.x, p.y};
}

bool same_segment(const OutlineSegment& a, const OutlineSegment& b) noexcept {
  return a.rect == b.rect && a.current == b.current && a.inside == b.inside && a.outside == b.outside;
}

class OutlineTracer {
 public:
  OutlineTracer(WorkingPlanes& planes, tech::PlaneId plane, const tech::TypeMask& inside)
      : t_(planes.plane(plane)), inside_types_(inside) {
    o_.plane = plane;
  }

  void run(db::Point start, Heading initial, HeadingMask mask, OutlineVisitor visit) {
    o_.current = initial;
    o_.rect = point_rect(start);
    if (!init()) {
      return;
    }
    extend();
    std::optional<OutlineSegment> first;
    for (;;) {
      o_.prev = o_.current;
      o_.current = o_.next;
      o_.inside = o_.next_in;
      o_.outside = o_.next_out;
      o_.rect = next_rect_;
      if (first && same_segment(o_, *first)) {
        return;  // a whole revolution without the visitor stopping
      }
      if (!first) {
        first = o_;
      }
      if (!next()) {
        return;
      }
      extend();
      if ((mask & heading_bit(o_.current)) != 0 && visit(o_)) {
        return;
      }
    }
  }

 private:
  [[nodiscard]] bool inside(StitchTile t) const noexcept { return t_.in(t, inside_types_); }
  [[nodiscard]] bool valid() const noexcept { return o_.next_in && o_.next_out; }

  /// plowSrOutlineInit.
  bool init() {
    o_.next = o_.current;
    next_rect_ = o_.rect;
    const bool ok = o_.current == Heading::north ? init_north() : init_south();
    if (!ok) {
      return false;
    }
    stack_outline();
    return valid();
  }

  bool init_north() {
    const db::Point p{o_.rect.x0, o_.rect.y0};
    const StitchTile out = t_.at(p);
    const StitchTile in = t_.at(db::Point{p.x - 1, p.y});
    if (!out || !in) {
      return false;
    }
    if (!inside(in)) {
      o_.next = Heading::west;
      o_.next_out = in;
    } else if (inside(out)) {
      o_.next = Heading::east;
      StitchTile o = t_.lb(out);
      while (o && t_.right(o) <= o_.rect.x0) {
        o = t_.tr(o);
      }
      o_.next_out = o;
    } else {
      o_.next_in = in;
    }
    return o_.next == Heading::north ? static_cast<bool>(o_.next_in) : static_cast<bool>(o_.next_out);
  }

  bool init_south() {
    const db::Point p{o_.rect.x0 - 1, o_.rect.y0 - 1};
    const StitchTile out = t_.at(p);
    const StitchTile in = t_.at(db::Point{p.x + 1, p.y});
    if (!out || !in) {
      return false;
    }
    if (!inside(in)) {
      o_.next = Heading::east;
      o_.next_out = in;
    } else if (inside(out)) {
      o_.next = Heading::west;
      StitchTile o = t_.rt(out);
      while (o && t_.left(o) >= o_.rect.x0) {
        o = t_.bl(o);
      }
      o_.next_out = o;
    } else {
      o_.next_in = in;
    }
    return o_.next == Heading::south ? static_cast<bool>(o_.next_in) : static_cast<bool>(o_.next_out);
  }

  /// EXTENDOUTLINE.
  void extend() noexcept {
    const StitchTile in = o_.next_in;
    const StitchTile out = o_.next_out;
    switch (o_.next) {
      case Heading::north:
        next_rect_.y1 = std::min(t_.top(out), t_.top(in));
        break;
      case Heading::south:
        next_rect_.y0 = std::max(t_.bottom(out), t_.bottom(in));
        break;
      case Heading::east:
        next_rect_.x1 = std::min(t_.right(in), t_.right(out));
        break;
      case Heading::west:
        next_rect_.x0 = std::max(t_.left(in), t_.left(out));
        break;
    }
  }

  /// STACKOUTLINE: the tiles along the far side of the tile just reached.
  void stack_outline() {
    stack_.clear();
    switch (o_.next) {
      case Heading::north:
        o_.next_out = stack_while(t_.tr(o_.next_in), [this](StitchTile t) { return t_.bottom(t) > next_rect_.y0; },
                                  &PlaneTiles::lb);
        break;
      case Heading::south:
        o_.next_out = stack_while(t_.bl(o_.next_in), [this](StitchTile t) { return t_.top(t) < next_rect_.y1; },
                                  &PlaneTiles::rt);
        break;
      case Heading::east:
        o_.next_in = stack_while(t_.rt(o_.next_out), [this](StitchTile t) { return t_.left(t) > next_rect_.x0; },
                                 &PlaneTiles::bl);
        break;
      case Heading::west:
        o_.next_in = stack_while(t_.lb(o_.next_out), [this](StitchTile t) { return t_.right(t) < next_rect_.x1; },
                                 &PlaneTiles::tr);
        break;
    }
  }

  template <typename Cond>
  StitchTile stack_while(StitchTile tp, Cond cond, StitchTile (PlaneTiles::*step)(StitchTile) const noexcept) {
    while (tp && cond(tp)) {
      stack_.push_back(tp);
      tp = (t_.*step)(tp);
    }
    return tp;
  }

  /// plowSrOutlineNext.
  bool next() {
    o_.next = o_.current;
    const bool forward = o_.current == Heading::north || o_.current == Heading::east;
    next_rect_ = point_rect(forward ? db::Point{o_.rect.x1, o_.rect.y1} : db::Point{o_.rect.x0, o_.rect.y0});
    if (!stack_.empty()) {
      next_from_stack();
    } else {
      next_from_primary();
      stack_outline();
    }
    return valid();
  }

  /// The tile stack is not empty: advance along the far side.
  void next_from_stack() {
    const StitchTile popped = stack_.back();
    stack_.pop_back();
    switch (o_.current) {
      case Heading::north:
        o_.next_out = inside(popped) ? t_.lb(popped) : popped;
        o_.next = inside(popped) ? Heading::east : Heading::north;
        break;
      case Heading::south:
        o_.next_out = inside(popped) ? t_.rt(popped) : popped;
        o_.next = inside(popped) ? Heading::west : Heading::south;
        break;
      case Heading::east:
        o_.next_in = inside(popped) ? popped : t_.bl(popped);
        o_.next = inside(popped) ? Heading::east : Heading::north;
        break;
      case Heading::west:
        o_.next_in = inside(popped) ? popped : t_.tr(popped);
        o_.next = inside(popped) ? Heading::west : Heading::south;
        break;
    }
    if (o_.next != o_.current && valid()) {
      stack_outline();
    }
  }

  /// The tile stack is empty: advance the primary tile, turning left or
  /// right or going straight.
  void next_from_primary() {
    switch (o_.current) {
      case Heading::north:
        next_north();
        break;
      case Heading::south:
        next_south();
        break;
      case Heading::east:
        next_east();
        break;
      case Heading::west:
        next_west();
        break;
    }
  }

  void next_north() {
    const StitchTile l = t_.rt(o_.next_in);
    if (!l || !inside(l)) {
      o_.next_out = l;
      o_.next = Heading::west;
      return;
    }
    StitchTile r = l;
    if (t_.right(l) <= next_rect_.x0) {
      for (r = t_.tr(l); r && t_.bottom(r) > next_rect_.y0; r = t_.lb(r)) {
      }
    }
    if (r && inside(r)) {
      o_.next_out = t_.tr(o_.next_in);
      o_.next = Heading::east;
    } else {
      o_.next_in = r ? l : StitchTile{};
    }
  }

  void next_south() {
    const StitchTile r = t_.lb(o_.next_in);
    if (!r || !inside(r)) {
      o_.next_out = r;
      o_.next = Heading::east;
      return;
    }
    StitchTile l = r;
    if (t_.left(r) >= next_rect_.x0) {
      for (l = t_.bl(r); l && t_.top(l) < next_rect_.y1; l = t_.rt(l)) {
      }
    }
    if (l && inside(l)) {
      o_.next_out = t_.bl(o_.next_in);
      o_.next = Heading::west;
    } else {
      o_.next_in = l ? r : StitchTile{};
    }
  }

  void next_east() {
    const StitchTile r = t_.tr(o_.next_out);
    StitchTile l = r;
    if (r && t_.top(r) <= next_rect_.y0) {
      for (l = t_.rt(r); l && t_.left(l) > next_rect_.x0; l = t_.bl(l)) {
      }
    }
    if (!r || !l) {
      o_.next_out = StitchTile{};
    } else if (!inside(l)) {
      o_.next_in = t_.rt(o_.next_out);
      o_.next = Heading::north;
    } else if (inside(r)) {
      o_.next_in = r;
      o_.next = Heading::south;
    } else {
      o_.next_out = r;
    }
  }

  void next_west() {
    const StitchTile l = t_.bl(o_.next_out);
    StitchTile r = l;
    if (l && t_.bottom(l) >= next_rect_.y0) {
      for (r = t_.lb(l); r && t_.right(r) < next_rect_.x0; r = t_.tr(r)) {
      }
    }
    if (!l || !r) {
      o_.next_out = StitchTile{};
    } else if (!inside(r)) {
      o_.next_in = t_.lb(o_.next_out);
      o_.next = Heading::south;
    } else if (inside(l)) {
      o_.next_in = l;
      o_.next = Heading::north;
    } else {
      o_.next_out = l;
    }
  }

  PlaneTiles t_;
  tech::TypeMask inside_types_;
  OutlineSegment o_;
  db::Rect next_rect_;
  std::vector<StitchTile> stack_;
};

}  // namespace

void trace_outline(WorkingPlanes& planes, tech::PlaneId plane, db::Point start, const tech::TypeMask& inside,
                   Heading initial, HeadingMask mask, OutlineVisitor visit) {
  if (initial != Heading::north && initial != Heading::south) {
    return;  // plowSrOutlineInit: "Illegal initialDir" (never reached by the rules)
  }
  OutlineTracer(planes, plane, inside).run(start, initial, mask, visit);
}

}  // namespace hefesto::plow
