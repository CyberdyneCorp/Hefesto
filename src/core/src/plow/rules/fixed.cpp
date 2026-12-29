// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Rules 17-23 (capability plow, "Covered, fixed, drag and contact rules";
// m12-plowing tasks.md 7.3): covered material drags what lies on its
// corners, fixed-width tiles move as a whole, fixed types drag their
// minimum-width stubs, and contacts couple their planes.
//
// Magic re-yanks and restarts these rules when an atomized rectangle
// leaves the yanked area (plowYankMore); the working planes hold the whole
// cell grown by the halo (Q-LEGACY-105), so there is nothing to restart.
//
// Ported from Magic VLSI 8.3.694 plow/PlowRules2.c:30-124 (prFixedLHS,
// prFixedRHS), :221-306 (prFixedDragStubs, plowDragEdgeProc), :320-348
// (prContactLHS, prContactRHS), :363-433 (prCoverTop, prCoverBot),
// Copyright (C) 1985, 1990 Regents of the University of California (see
// THIRD_PARTY_NOTICES.md).
//
// Owner: ENGINE (openspec/changes/m12-plowing design D3).

#include <algorithm>
#include <limits>

#include "hefesto/plow/rules/rules.hpp"
#include "hefesto/plow/rules/search.hpp"
#include "hefesto/tech/technology.hpp"
#include "plow/rules/rules_util.hpp"

namespace hefesto::plow {

namespace {

void atomize_propagate(RuleContext& ctx, tech::PlaneId plane, const db::Rect& rect) {
  (void)atomize(ctx.planes, plane, rect, [&](const Edge& f) {
    ctx.propagate(f);
    return false;
  });
}

/// The LHS of tile `tp` moved by `distance`, unless it has moved that far.
void move_tile_lhs(RuleContext& ctx, const PlaneTiles& t, tech::PlaneId plane, StitchTile tp, Wide distance) {
  const db::Coord target = plus(t.left(tp), distance);
  if (t.trail(tp) < target) {
    atomize_propagate(ctx, plane, db::Rect{t.left(tp), t.bottom(tp), target, t.top(tp)});
  }
}

/// prCoverTop / prCoverBot.
void cover(RuleContext& ctx, const Edge& e, bool top) {
  const PlaneTiles t(ctx.planes.plane(e.plane));
  const StitchTile corner = t.at(db::Point{e.x - 1, top ? e.ytop : e.ybot - 1});
  if (!corner || t.type(corner) == tech::kSpace) {
    return;
  }
  const tech::TileType rtype = t.type(corner);
  const auto search = [&](std::span<const PlowRule> rules) {
    for (const PlowRule& rule : rules) {
      const db::Rect area = top ? db::Rect{e.x - 1, e.ytop, e.newx, plus(e.ytop, rule.dist)}
                                : db::Rect{e.x - 1, plus(e.ybot, -Wide{rule.dist}), e.newx, e.ybot};
      (void)shadow(ctx.planes, e.plane, area, rule.oktypes, [&](const Edge& impacted) {
        apply_rule(ctx, e, impacted, nullptr);
        return false;
      });
    }
  };
  search(ctx.tables.width(e.ltype, rtype));
  search(ctx.tables.spacing(e.ltype, rtype));
}

/// The fixed-type tiles along the top (right to left) and the bottom
/// (left to right) of `r` move with it (prFixedRHS).
void move_fixed_neighbours(RuleContext& ctx, const PlaneTiles& t, const Edge& e, StitchTile r, Wide distance) {
  const tech::TypeMask& fixed = ctx.types.fixed;
  for (StitchTile tp = t.rt(r); tp && t.right(tp) > t.left(r); tp = t.bl(tp)) {
    if (t.in(tp, fixed)) {
      move_tile_lhs(ctx, t, e.plane, tp, distance);
    }
  }
  for (StitchTile tp = t.lb(r); tp && t.left(tp) < t.right(r); tp = t.tr(tp)) {
    if (t.in(tp, fixed)) {
      move_tile_lhs(ctx, t, e.plane, tp, distance);
    }
  }
}

/// plowDragEdgeProc: a space | stub edge at most a minimum width left of
/// the moving edge is dragged along.
void drag_edge(RuleContext& ctx, const Edge& moving, const Edge& lhs) {
  if (lhs.ltype != tech::kSpace || Wide{lhs.x} + ctx.halo < moving.x) {
    return;
  }
  constexpr Wide kNone = std::numeric_limits<Wide>::max();
  Wide width = kNone;
  for (const PlowRule& rule : ctx.tables.width(lhs.ltype, lhs.rtype)) {
    width = std::min<Wide>(width, rule.dist);
  }
  for (const PlowRule& rule : ctx.tables.spacing(moving.rtype, moving.ltype)) {
    if (!rule.oktypes.test(tech::kSpace)) {
      width = std::min<Wide>(width, rule.dist);
    }
  }
  if (width != kNone && Wide{moving.x} - lhs.x <= width) {
    ctx.propagate(lhs);
  }
}

/// prContactLHS / prContactRHS: the edge's area atomized on every other
/// plane of the contact.
void couple_planes(RuleContext& ctx, const Edge& e, tech::TileType contact) {
  const tech::PlaneMask planes = ctx.technology.contact_planes(contact) & ~tech::plane_bit(e.plane);
  for (std::size_t p = tech::kFirstUserPlane; p < ctx.planes.plane_count(); ++p) {
    const auto plane = static_cast<tech::PlaneId>(p);
    if ((planes & tech::plane_bit(plane)) != 0) {
      atomize_propagate(ctx, plane, edge_rect(e));
    }
  }
}

}  // namespace

void cover_top(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> /*rules*/) {
  cover(ctx, edge, true);
}

void cover_bottom(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> /*rules*/) {
  cover(ctx, edge, false);
}

void fixed_lhs(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> /*rules*/) {
  const PlaneTiles t(ctx.planes.plane(edge.plane));
  const Wide distance = Wide{edge.newx} - edge.x;
  for (StitchTile l = t.at(db::Point{edge.x - 1, edge.ybot}); l && t.bottom(l) < edge.ytop; l = t.rt(l)) {
    move_tile_lhs(ctx, t, edge.plane, l, distance);
  }
}

void fixed_rhs(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> /*rules*/) {
  const PlaneTiles t(ctx.planes.plane(edge.plane));
  const Wide distance = Wide{edge.newx} - edge.x;
  for (StitchTile r = t.at(db::Point{edge.x, edge.ytop - 1}); r && t.top(r) > edge.ybot; r = t.lb(r)) {
    const db::Coord target = plus(t.right(r), distance);
    if (t.lead(r) < target) {
      atomize_propagate(ctx, edge.plane, db::Rect{t.right(r), t.bottom(r), target, t.top(r)});
    }
    move_fixed_neighbours(ctx, t, edge, r, distance);
  }
}

void drag_stubs(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> /*rules*/) {
  const PlaneTiles t(ctx.planes.plane(edge.plane));
  const Wide distance = Wide{edge.newx} - edge.x;
  for (StitchTile l = t.at(db::Point{edge.x - 1, edge.ybot}); l && t.bottom(l) < edge.ytop; l = t.rt(l)) {
    const db::Rect atom{t.left(l), t.bottom(l), plus(t.left(l), distance), t.top(l)};
    if (t.trail(l) < atom.x1) {
      (void)atomize(ctx.planes, edge.plane, atom, [&](const Edge& lhs) {
        drag_edge(ctx, edge, lhs);
        return false;
      });
    }
  }
}

void contact_lhs(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> /*rules*/) {
  couple_planes(ctx, edge, edge.ltype);
}

void contact_rhs(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> /*rules*/) {
  couple_planes(ctx, edge, edge.rtype);
}

}  // namespace hefesto::plow
