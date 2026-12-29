// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The inside sliver rule 14 (capability plow, "Inside sliver rule";
// m12-plowing tasks.md 7.2) with the Q-LEGACY-102 branch
// (inside_sliver_coords): an initial edge lower than the DRC halo must not
// leave material above or below it closer than a rule distance to the
// moving LHS. Magic's search for that material is named a final-area
// search (plowSrFinalArea) but is an area search over the original tile
// coordinates; with magic-compat ON Hefesto does the same, with it OFF it
// tests each tile's final coordinates.
//
// Ported from Magic VLSI 8.3.694 plow/PlowRules3.c:70-401 (prInSliver,
// plowInSliverProc, scanDown, scanDownError, scanUp, scanUpError,
// plowSrFinalArea), Copyright (C) 1985, 1990 Regents of the University of
// California (see THIRD_PARTY_NOTICES.md).
//
// Owner: ENGINE (openspec/changes/m12-plowing design D3).

#include <algorithm>
#include <optional>

#include "hefesto/plow/rules/rules.hpp"
#include "hefesto/plow/rules/search.hpp"
#include "hefesto/tech/technology.hpp"
#include "plow/rules/rules_util.hpp"

namespace hefesto::plow {

namespace {

/// One side (top or bottom) of prInSliver: the struct inarg.
class InsideSliver {
 public:
  InsideSliver(RuleContext& ctx, const Edge& edge, bool top)
      : ctx_(ctx), e_(edge), top_(top), t_(ctx.planes.plane(edge.plane)) {}

  /// plowSrFinalArea over the one-unit strip beyond the edge's end, with
  /// plowInSliverProc.
  void run() {
    const db::Rect strip = top_ ? db::Rect{e_.x - 1, e_.ytop, e_.newx, e_.ytop + 1}
                                : db::Rect{e_.x - 1, e_.ybot - 1, e_.newx, e_.ybot};
    (void)ctx_.planes.plane(e_.plane).enumerate(strip, tech::TypeMask::all(),
                                                [this](const db::TileView& v) { return !visit(v); });
  }

 private:
  /// plowInSliverProc; true stops the strip search.
  bool visit(const db::TileView& v) {
    const db::Coord lead = t_.lead(PlaneTiles::handle(v));
    if (!t0_) {
      t0_ = v.type;
      x0_ = e_.x;
      x1_ = std::min(e_.newx, lead);
      return finish_if_last(lead);
    }
    if (v.type == *t0_) {
      x1_ = std::max(x1_, std::min(e_.newx, lead));
      return finish_if_last(lead);
    }
    const tech::TileType t1 = v.type;
    scan(*t0_);
    if (can_slide_past(t1)) {
      x0_ = x1_;
      x1_ = e_.newx;
      scan(t1);
    }
    return true;
  }

  bool finish_if_last(db::Coord lead) {
    if (lead >= e_.newx) {
      scan(*t0_);
      return true;
    }
    return false;
  }

  /// Whether the moving LHS may slide past the t0 | t1 edge, so the t1
  /// side is searched too.
  [[nodiscard]] bool can_slide_past(tech::TileType t1) const noexcept {
    const tech::TypeMask& covered = ctx_.types.covered;
    const bool both_material = e_.ltype != tech::kSpace && e_.rtype != tech::kSpace;
    return !both_material && !covered.test(*t0_) && !covered.test(t1) && *t0_ == e_.ltype && t1 == e_.rtype;
  }

  /// scanDown / scanUp: the spacing rules, then the width rules, of
  /// (type, l) taller than the edge and not penumbra-only.
  void scan(tech::TileType type) {
    scan_rules(ctx_.tables.spacing(type, e_.ltype));
    scan_rules(ctx_.tables.width(type, e_.ltype));
  }

  void scan_rules(std::span<const PlowRule> rules) {
    const db::Coord height = e_.ytop - e_.ybot;
    for (const PlowRule& rule : rules) {
      if (rule.has(rule_flags::kPenumbraOnly) || rule.dist <= height) {
        continue;
      }
      const db::Rect area = top_ ? db::Rect{x0_, plus(e_.ytop, -Wide{rule.dist}), x1_, e_.ybot}
                                 : db::Rect{x0_, e_.ytop, x1_, plus(e_.ybot, rule.dist)};
      search_errors(rule, area);
    }
  }

  /// scanDownError / scanUpError over the tiles not of the rule's ok-types.
  void search_errors(const PlowRule& rule, const db::Rect& area) {
    const db::Plane& plane = ctx_.planes.plane(rule.plane);
    const PlaneTiles tiles(ctx_.planes.plane(rule.plane));
    const db::Rect search = ctx_.magic_compat ? area : db::Rect{db::whole_plane().x0, area.y0, area.x1, area.y1};
    (void)plane.enumerate(search, ~rule.oktypes, [&](const db::TileView& v) {
      const StitchTile h = PlaneTiles::handle(v);
      const SliverSpan span = inside_sliver_coords(v.area, tiles.trail(h), tiles.lead(h), ctx_.magic_compat);
      const bool seen = ctx_.magic_compat || (span.x0 < area.x1 && span.x1 > area.x0);
      if (seen && span.x0 >= area.x0) {
        const db::Rect atom{v.area.x0, std::max(v.area.y0, area.y0), e_.newx, std::min(v.area.y1, area.y1)};
        (void)atomize(ctx_.planes, rule.plane, atom, [this](const Edge& f) {
          ctx_.propagate(f);
          return false;
        });
      }
      return true;
    });
  }

  RuleContext& ctx_;
  const Edge& e_;
  bool top_;
  PlaneTiles t_;
  std::optional<tech::TileType> t0_;
  db::Coord x0_ = 0;
  db::Coord x1_ = 0;
};

}  // namespace

SliverSpan inside_sliver_coords(const db::Rect& original, db::Coord trail, db::Coord lead,
                                bool magic_compat) noexcept {
  return magic_compat ? SliverSpan{original.x0, original.x1} : SliverSpan{trail, lead};
}

void inside_sliver(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> /*rules*/) {
  if ((edge.flags & kEdgeInitial) == 0 || Wide{edge.ytop} - edge.ybot >= ctx.halo) {
    return;
  }
  InsideSliver(ctx, edge, true).run();
  InsideSliver(ctx, edge, false).run();
}

}  // namespace hefesto::plow
