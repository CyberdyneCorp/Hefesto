// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Rules 1-9 (capability plow, "Umbra rules", "Penumbra rules",
// "Fixed-RHS penumbra rules"; m12-plowing tasks.md 7.1): the clear umbra,
// the umbra width and spacing rules with the Q-LEGACY-100 branch
// (umbra_rule_filter), the top and bottom penumbra rules following the
// outline of each rule's outline types, and the penumbra rules of a fixed
// RHS without spacing rules.
//
// Ported from Magic VLSI 8.3.694 plow/PlowRules1.c:74-359 (prClearUmbra,
// prUmbra, prPenumbraTop, prPenumbraBot, plowPenumbraTopProc,
// plowPenumbraBotProc, plowPenumbraRule) and plow/PlowRules2.c:152-206
// (prFixedPenumbraTop, prFixedPenumbraBot), Copyright (C) 1985, 1990
// Regents of the University of California (see THIRD_PARTY_NOTICES.md).
//
// Owner: ENGINE (openspec/changes/m12-plowing design D3).

#include "hefesto/plow/rules/rules.hpp"
#include "hefesto/plow/rules/search.hpp"
#include "plow/rules/rules_util.hpp"

namespace hefesto::plow {

namespace {

constexpr HeadingMask kPenumbraHeadings =
    heading_bit(Heading::west) | heading_bit(Heading::north) | heading_bit(Heading::south);

/// The shadow search of a rule with the impact formula (plowApplyRule).
void shadow_apply(RuleContext& ctx, const Edge& moving, tech::PlaneId plane, const db::Rect& area,
                  const tech::TypeMask& ok, const PlowRule* rule) {
  (void)shadow(ctx.planes, plane, area, ok, [&](const Edge& impacted) {
    apply_rule(ctx, moving, impacted, rule);
    return false;
  });
}

/// The extension search past a westward turn of the penumbra outline
/// (plowPenumbraRule): only impacted edges whose LHS is an ok-type.
void shadow_penumbra_extension(RuleContext& ctx, const Edge& moving, const PlowRule& rule, const db::Rect& area) {
  (void)shadow(ctx.planes, rule.plane, area, rule.oktypes, [&](const Edge& impacted) {
    if (rule.oktypes.test(impacted.ltype)) {
      apply_rule(ctx, moving, impacted, &rule);
    }
    return false;
  });
}

/// plowPenumbraTopProc for one rule; `clip` is (newx + d, ytop + d).
bool penumbra_top_segment(RuleContext& ctx, const Edge& moving, const PlowRule& rule, db::Point clip,
                          const OutlineSegment& s) {
  if (s.current == Heading::south || s.rect.x0 >= clip.x) {
    return true;
  }
  db::Rect area = s.rect;
  bool last = false;
  if (area.y1 >= clip.y) {
    last = true;
    area.y1 = clip.y;
  }
  area.x1 = clip.x;
  if (s.current == Heading::west) {
    if (s.rect.y1 < clip.y) {
      shadow_penumbra_extension(ctx, moving, rule, db::Rect{s.rect.x1 - 1, s.rect.y1, clip.x, clip.y});
    }
    return true;
  }
  shadow_apply(ctx, moving, rule.plane, area, rule.oktypes, &rule);
  return last;
}

/// plowPenumbraBotProc for one rule; `clip` is (newx + d, ybot - d).
bool penumbra_bottom_segment(RuleContext& ctx, const Edge& moving, const PlowRule& rule, db::Point clip,
                             const OutlineSegment& s) {
  if (s.current == Heading::north || s.rect.x0 >= clip.x) {
    return true;
  }
  db::Rect area = s.rect;
  bool last = false;
  if (area.y0 <= clip.y) {
    last = true;
    area.y0 = clip.y;
  }
  area.x1 = clip.x;
  if (s.current == Heading::west) {
    if (s.rect.y0 > clip.y) {
      shadow_penumbra_extension(ctx, moving, rule, db::Rect{s.rect.x1 - 1, clip.y, clip.x, s.rect.y0});
    }
    return true;
  }
  shadow_apply(ctx, moving, rule.plane, area, rule.oktypes, &rule);
  return last;
}

/// prFixedPenumbraTop / Bot: the spacing rules of (l, t), t the type
/// diagonally beside the edge's LHS, applied above (`top`) or below it.
void fixed_penumbra(RuleContext& ctx, const Edge& e, bool top) {
  const PlaneTiles t(ctx.planes.plane(e.plane));
  const StitchTile corner = t.at(db::Point{e.x - 1, top ? e.ytop : e.ybot - 1});
  if (!corner) {
    return;
  }
  for (const PlowRule& rule : ctx.tables.spacing(e.ltype, t.type(corner))) {
    const db::Rect area = top ? db::Rect{e.x - 1, e.ytop, e.newx, plus(e.ytop, rule.dist)}
                              : db::Rect{e.x - 1, plus(e.ybot, -Wide{rule.dist}), e.newx, e.ybot};
    shadow_apply(ctx, e, rule.plane, area, rule.oktypes, nullptr);
  }
}

}  // namespace

void clear_umbra(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> /*rules*/) {
  shadow_apply(ctx, edge, edge.plane, edge_rect(edge), tech::TypeMask::of(edge.rtype), nullptr);
}

void umbra(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> rules) {
  db::Rect area = edge_rect(edge);
  for (const PlowRule& rule : rules) {
    if (!umbra_rule_filter(rule, ctx.magic_compat)) {
      continue;
    }
    area.x1 = plus(edge.newx, rule.dist);
    shadow_apply(ctx, edge, rule.plane, area, rule.oktypes, &rule);
  }
}

void penumbra_top(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> rules) {
  for (const PlowRule& rule : rules) {
    const db::Point clip{plus(edge.newx, rule.dist), plus(edge.ytop, rule.dist)};
    trace_outline(ctx.planes, edge.plane, db::Point{edge.x, edge.ytop}, rule.ltypes, Heading::north,
                  kPenumbraHeadings,
                  [&](const OutlineSegment& s) { return penumbra_top_segment(ctx, edge, rule, clip, s); });
  }
}

void penumbra_bottom(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> rules) {
  for (const PlowRule& rule : rules) {
    const db::Point clip{plus(edge.newx, rule.dist), plus(edge.ybot, -Wide{rule.dist})};
    trace_outline(ctx.planes, edge.plane, db::Point{edge.x, edge.ybot}, ~rule.ltypes, Heading::south,
                  kPenumbraHeadings,
                  [&](const OutlineSegment& s) { return penumbra_bottom_segment(ctx, edge, rule, clip, s); });
  }
}

void fixed_penumbra_top(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> /*rules*/) {
  fixed_penumbra(ctx, edge, true);
}

void fixed_penumbra_bottom(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> /*rules*/) {
  fixed_penumbra(ctx, edge, false);
}

}  // namespace hefesto::plow
