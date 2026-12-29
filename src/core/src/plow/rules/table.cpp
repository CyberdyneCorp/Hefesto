// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The rule table and its application (capability plow, "Plow search
// rules"; m12-plowing tasks.md 7.1), the impact formula, and the
// illegal-pair test of the DRC style.
//
// Ported from Magic VLSI 8.3.694 plow/PlowMain.c:1652-1743
// (plowApplySearchRules), :2045-2200 (PlowAfterTech, plowInitRule),
// plow/PlowRules1.c:826-846 (plowApplyRule) and plow/PlowRules2.c:603-612
// (the legal-edge test of plowIllegalTopProc), Copyright (C) 1985, 1990
// Regents of the University of California (see THIRD_PARTY_NOTICES.md).
//
// Owner: ENGINE (openspec/changes/m12-plowing design D3).

#include <algorithm>

#include "hefesto/drc/types.hpp"
#include "hefesto/plow/rules/rules.hpp"
#include "hefesto/plow/rules/width.hpp"
#include "hefesto/tech/technology.hpp"
#include "plow/rules/rules_util.hpp"

namespace hefesto::plow {

namespace {

/// The LHS and RHS types of every non-empty width (or spacing) bin.
struct BinSides {
  tech::TypeMask left;
  tech::TypeMask right;
};

BinSides bin_sides(const PlowRuleTables& tables, bool width) {
  BinSides sides;
  const std::size_t n = std::min(tables.type_count(), tech::kMaxTileTypes);
  for (std::size_t i = 0; i < n; ++i) {
    for (std::size_t j = 0; j < n; ++j) {
      const auto l = static_cast<tech::TileType>(i);
      const auto r = static_cast<tech::TileType>(j);
      if (!(width ? tables.width(l, r) : tables.spacing(l, r)).empty()) {
        sides.left.set(l);
        sides.right.set(r);
      }
    }
  }
  return sides;
}

tech::TypeMask all_but_space() {
  tech::TypeMask m = tech::TypeMask::all();
  m.clear_type(tech::kSpace);
  return m;
}

/// The list a table entry hands its rule, or false when the entry is
/// skipped (RTE_NOSPACING with spacing rules).
bool rule_list(RuleContext& ctx, const RuleEntry& entry, const Edge& edge, const std::vector<PlowRule>& real,
               std::span<const PlowRule>& out) {
  switch (entry.list) {
    case RuleList::none:
      out = {};
      return true;
    case RuleList::real_width:
      out = real;
      return true;
    case RuleList::min_width:
      out = ctx.tables.width(edge.ltype, edge.rtype);
      return true;
    case RuleList::spacing:
      out = ctx.tables.spacing(edge.ltype, edge.rtype);
      return true;
    case RuleList::no_spacing:
      out = {};
      return ctx.tables.spacing(edge.ltype, edge.rtype).empty();
  }
  return false;
}

}  // namespace

std::vector<RuleEntry> search_rule_table(const PlowRuleTables& tables, const tech::PlowTypes& types) {
  const tech::TypeMask all = tech::TypeMask::all();
  const tech::TypeMask non_space = all_but_space();
  const BinSides w = bin_sides(tables, true);
  const BinSides s = bin_sides(tables, false);
  const tech::TypeMask not_fixed = ~types.fixed;
  tech::TypeMask drags_stubs = ~types.drag;
  drags_stubs.clear_type(tech::kSpace);
  return {
      {"clear umbra", all, non_space, RuleList::none, &clear_umbra},
      {"umbra width", w.left, w.right, RuleList::real_width, &umbra},
      {"umbra spacing", s.left, s.right, RuleList::spacing, &umbra},
      {"top penumbra width", w.left, w.right, RuleList::real_width, &penumbra_top},
      {"top penumbra spacing", s.left, s.right, RuleList::spacing, &penumbra_top},
      {"bottom penumbra width", w.left, w.right, RuleList::real_width, &penumbra_bottom},
      {"bottom penumbra spacing", s.left, s.right, RuleList::spacing, &penumbra_bottom},
      {"top penumbra spacing (RHS fixed-width)", all, types.fixed, RuleList::no_spacing, &fixed_penumbra_top},
      {"bottom penumbra spacing (RHS fixed-width)", all, types.fixed, RuleList::no_spacing, &fixed_penumbra_bottom},
      {"top width slivers", w.left, w.right, RuleList::min_width, &sliver_top},
      {"top spacing slivers", s.left, s.right, RuleList::spacing, &sliver_top},
      {"bottom width slivers", w.left, w.right, RuleList::min_width, &sliver_bottom},
      {"bottom spacing slivers", s.left, s.right, RuleList::spacing, &sliver_bottom},
      {"inside slivers", not_fixed, not_fixed, RuleList::none, &inside_sliver},
      {"top illegal edges", all, all, RuleList::none, &illegal_top},
      {"bottom illegal edges", all, all, RuleList::none, &illegal_bottom},
      {"top covering", types.covered, all, RuleList::none, &cover_top},
      {"bottom covering", types.covered, all, RuleList::none, &cover_bottom},
      {"LHS is fixed", types.fixed, all, RuleList::none, &fixed_lhs},
      {"RHS is fixed", all, types.fixed, RuleList::none, &fixed_rhs},
      {"RHS fixed dragging stubs", drags_stubs, types.drag, RuleList::none, &drag_stubs},
      {"LHS is contact", types.contacts, all, RuleList::none, &contact_lhs},
      {"RHS is contact", all, types.contacts, RuleList::none, &contact_rhs},
  };
}

void apply_search_rules(RuleContext& ctx, std::span<const RuleEntry> table, const Edge& edge) {
  // plowBuildWidthRules runs once per edge, before the rules.
  const std::vector<PlowRule> real = real_width_rules(ctx.planes, ctx.tables, edge);
  for (const RuleEntry& entry : table) {
    if (!entry.ltypes.test(edge.ltype) || !entry.rtypes.test(edge.rtype)) {
      continue;
    }
    std::span<const PlowRule> rules;
    if (rule_list(ctx, entry, edge, real, rules)) {
      entry.fn(ctx, edge, rules);
    }
  }
}

void apply_rule(RuleContext& ctx, const Edge& moving, const Edge& impacted, const PlowRule* rule) {
  const Wide oldsep = Wide{impacted.x} - moving.x;
  const Wide newsep = std::min(Wide{rule != nullptr ? rule->dist : 0}, oldsep);
  const Wide newx = moving.newx + newsep;
  if (newx > impacted.newx) {
    Edge queued = impacted;
    queued.newx = clamp_coord(newx);
    ctx.propagate(queued);
  }
}

bool umbra_rule_filter(const PlowRule& rule, bool magic_compat) noexcept {
  return magic_compat || !rule.has(rule_flags::kPenumbraOnly);
}

bool illegal_pair(const drc::RuleSet& drc, tech::TileType l, tech::TileType b) noexcept {
  const auto rules = drc.rules(l, b);
  return std::any_of(rules.begin(), rules.end(), [b](const drc::Rule& r) { return !r.ok.test(b); });
}

}  // namespace hefesto::plow
