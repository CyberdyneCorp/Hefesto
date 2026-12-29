// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Sliver rules 10-13 (capability plow, "Sliver rules"; m12-plowing
// tasks.md 7.2). For each rule of the list, pass 1 follows the outline of
// the rule's outline types above (top) or the complement below (bottom)
// the moving edge and finds how far the material forming a sliver must
// move; pass 2 follows it again and queues its vertical edges.
//
// Magic keeps the sliver type as -1 until the outline's first vertical
// segment at the edge sets it, and indexes its rule tables with it only
// after that (the trace starts at the edge's end, so a vertical segment at
// that y comes first); Hefesto keeps it unset and finds no sliver while it
// is.
//
// Ported from Magic VLSI 8.3.694 plow/PlowRules1.c:360-805 (prSliverTop,
// prSliverBot, plowSliverTopMove, plowSliverBotMove, plowSliverTopExtent,
// plowSliverBotExtent, plowSliverApplyRules), Copyright (C) 1985, 1990
// Regents of the University of California (see THIRD_PARTY_NOTICES.md).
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

constexpr HeadingMask kExtentHeadings =
    heading_bit(Heading::north) | heading_bit(Heading::east) | heading_bit(Heading::south);
constexpr HeadingMask kMoveHeadings = heading_bit(Heading::north) | heading_bit(Heading::south);

bool breaks_any(std::span<const PlowRule> rules, tech::TileType far, db::Coord far_dist) {
  return std::any_of(rules.begin(), rules.end(),
                     [&](const PlowRule& r) { return r.dist > far_dist && !r.oktypes.test(far); });
}

/// One sliver rule (top or bottom) for one moving edge: the applyRule
/// fields ar_clip, ar_slivtype, ar_lastx and ar_mustmove.
class Sliver {
 public:
  Sliver(RuleContext& ctx, const Edge& edge, bool top)
      : ctx_(ctx), e_(edge), top_(top), t_(ctx.planes.plane(edge.plane)) {
    const db::Coord max_dist = ctx.tables.max_dist(edge.ltype);
    clip_ = db::Point{edge.newx, top ? plus(edge.ytop, max_dist) : plus(edge.ybot, -Wide{max_dist})};
  }

  void run(const PlowRule& rule) {
    sliv_.reset();
    lastx_ = must_move_ = e_.x;
    const db::Point start{e_.x, top_ ? e_.ytop : e_.ybot};
    const tech::TypeMask inside = top_ ? rule.ltypes : ~rule.ltypes;
    const Heading initial = top_ ? Heading::north : Heading::south;
    trace_outline(ctx_.planes, e_.plane, start, inside, initial, kExtentHeadings,
                  [this](const OutlineSegment& s) { return extent(s); });
    if (must_move_ > e_.x) {
      trace_outline(ctx_.planes, e_.plane, start, inside, initial, kMoveHeadings,
                    [this](const OutlineSegment& s) { return move(s); });
    }
  }

 private:
  /// The vertical direction followed away from the edge, and back.
  [[nodiscard]] Heading away() const noexcept { return top_ ? Heading::north : Heading::south; }
  [[nodiscard]] Heading back() const noexcept { return top_ ? Heading::south : Heading::north; }
  /// The material side of a segment: outside above the edge (the outline
  /// of the outline types), inside below it (the complement's outline).
  [[nodiscard]] StitchTile material(const OutlineSegment& s) const noexcept { return top_ ? s.outside : s.inside; }
  [[nodiscard]] StitchTile far_side(const OutlineSegment& s) const noexcept { return top_ ? s.inside : s.outside; }

  /// plowSliverTopExtent / plowSliverBotExtent.
  bool extent(const OutlineSegment& s) {
    if (s.current == back()) {
      return true;
    }
    if (s.current == away()) {
      return extent_vertical(s);
    }
    return extent_east(s);
  }

  bool extent_vertical(const OutlineSegment& s) {
    const db::Coord nx = t_.trail(material(s));
    if (nx < lastx_) {
      return true;  // turned left in final coordinates
    }
    const bool last = nx >= clip_.x || (top_ ? s.rect.y1 >= clip_.y : s.rect.y0 <= clip_.y);
    if ((top_ ? s.rect.y0 == e_.ytop : s.rect.y1 == e_.ybot)) {
      sliv_ = t_.type(material(s));
    }
    const bool check = s.prev == Heading::west || (s.prev == away() && nx > lastx_);
    lastx_ = nx;
    if (check) {
      apply(s, std::min(nx, clip_.x));
    }
    return last;
  }

  bool extent_east(const OutlineSegment& s) {
    const bool last = s.rect.x1 >= clip_.x;
    if (!sliv_) {
      return last;
    }
    db::Coord xmove = clip_.x;
    const StitchTile next_material = top_ ? s.next_out : s.next_in;
    if (s.next == away() && t_.trail(next_material) < xmove) {
      xmove = t_.trail(next_material);
    }
    apply(s, xmove);
    return last;
  }

  /// plowSliverApplyRules on the segment's far material.
  void apply(const OutlineSegment& s, db::Coord xmove) {
    if (!sliv_) {
      return;
    }
    const db::Coord far_dist = top_ ? s.rect.y0 - e_.ytop : e_.ybot - s.rect.y1;
    const tech::TileType far = t_.type(far_side(s));
    if (breaks_any(ctx_.tables.width(e_.ltype, *sliv_), far, far_dist) ||
        breaks_any(ctx_.tables.spacing(e_.ltype, *sliv_), far, far_dist)) {
      must_move_ = xmove;
    }
  }

  /// plowSliverTopMove / plowSliverBotMove.
  bool move(const OutlineSegment& s) {
    if (s.current == back() || t_.trail(material(s)) >= must_move_) {
      return true;
    }
    const StitchTile left = top_ ? s.inside : s.outside;
    Edge edge = rule_edge(s.rect, must_move_, s.plane, t_.type(left), t_.type(material(s)));
    const Wide howfar = Wide{e_.newx} - e_.x;
    if (ctx_.types.fixed.test(edge.rtype) && edge.newx > Wide{edge.x} + howfar) {
      edge.newx = plus(edge.x, howfar);
    }
    ctx_.propagate(edge);
    return false;
  }

  RuleContext& ctx_;
  const Edge& e_;
  bool top_;
  PlaneTiles t_;
  db::Point clip_;
  std::optional<tech::TileType> sliv_;
  db::Coord lastx_ = 0;
  db::Coord must_move_ = 0;
};

void slivers(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> rules, bool top) {
  if (ctx.tables.max_dist(edge.ltype) == 0) {
    return;
  }
  Sliver sliver(ctx, edge, top);
  for (const PlowRule& rule : rules) {
    sliver.run(rule);
  }
}

}  // namespace

void sliver_top(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> rules) {
  slivers(ctx, edge, rules, true);
}

void sliver_bottom(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> rules) {
  slivers(ctx, edge, rules, false);
}

}  // namespace hefesto::plow
