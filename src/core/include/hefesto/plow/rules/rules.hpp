// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The plow search rules (capability plow, "Plow search rules" and the
// requirements of each rule; openspec/changes/m12-plowing design D6, D8,
// tasks.md 7.1-7.3). Edge processing applies, for each moving paint edge,
// the rules of the table whose LHS and RHS sets hold the edge's types, in
// table order, each with its rule list (none, the real-width list, W[l][r]
// or S[l][r]). A rule queues the edges it impacts through the context's
// `propagate` callback (Magic's plowPropagateProcPtr: the edge queue while
// plowing, the jog recorder while straightening).
//
// Branch points (design D6):
// - Q-LEGACY-100 umbra_rule_filter: with magic-compat ON the umbra width
//   and spacing rules apply penumbra-only rules too, as Magic; with it OFF
//   they skip them.
// - Q-LEGACY-102 inside_sliver_coords: with magic-compat ON the inside
//   sliver rule searches original tile coordinates, as Magic; with it OFF
//   final ([trail, lead]) coordinates.
//
// Rule 24 (find cells) is the cell rule of tasks.md 7.4 and is not in the
// table yet.
//
// Ported from Magic VLSI 8.3.694 plow/PlowMain.c:1652-1743
// (plowApplySearchRules), :2045-2200 (PlowAfterTech, the rule table),
// plow/PlowRules1.c, plow/PlowRules2.c:60-850 and plow/PlowRules3.c,
// Copyright (C) 1985, 1990 Regents of the University of California (see
// THIRD_PARTY_NOTICES.md).
//
// Owner: ENGINE (openspec/changes/m12-plowing design D3).

#pragma once

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/plow/plane/working_planes.hpp"
#include "hefesto/plow/queue/edge_queue.hpp"
#include "hefesto/plow/tech/rules.hpp"
#include "hefesto/tech/types.hpp"
#include "hefesto/util/function_ref.hpp"

namespace hefesto::drc {
class RuleSet;
}

namespace hefesto::tech {
class Technology;
struct PlowTypes;
}  // namespace hefesto::tech

namespace hefesto::plow {

/// Queues (or records) an impacted edge: plowPropagateProcPtr.
using Propagate = util::FunctionRef<void(const Edge&)>;

/// What a rule reads besides the moving edge: the working planes, the
/// plow rule tables of the DRC style, the `plowing` sets, the technology
/// (contact planes), the DRC style itself (illegal edges; its halo is H),
/// the magic-compat setting and the propagate callback.
struct RuleContext {
  WorkingPlanes& planes;
  const PlowRuleTables& tables;
  const tech::PlowTypes& types;
  const tech::Technology& technology;
  const drc::RuleSet& drc;
  db::Coord halo = 0;  // DRCTechHalo
  bool magic_compat = true;
  Propagate propagate;
};

/// The rule list a table entry hands its rule (RTE_*).
enum class RuleList : std::uint8_t {
  none,        // RTE_NULL
  real_width,  // RTE_REALWIDTH: real_width_rules()
  min_width,   // RTE_MINWIDTH: W[l][r]
  spacing,     // RTE_SPACING: S[l][r]
  no_spacing,  // RTE_NOSPACING: runs only when S[l][r] is empty
};

using RuleFn = void (*)(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> rules);

/// One row of the rule table (RuleTableEntry).
struct RuleEntry {
  std::string_view name;
  tech::TypeMask ltypes;
  tech::TypeMask rtypes;
  RuleList list = RuleList::none;
  RuleFn fn = nullptr;
};

/// PlowAfterTech: the search rules 1-23 in order, their LHS and RHS sets
/// built from the rule tables (the types of any width or spacing bin) and
/// the `plowing` sets.
[[nodiscard]] std::vector<RuleEntry> search_rule_table(const PlowRuleTables& tables, const tech::PlowTypes& types);

/// plowApplySearchRules: every entry whose sets hold the edge's types, in
/// order, with its rule list.
void apply_search_rules(RuleContext& ctx, std::span<const RuleEntry> table, const Edge& edge);

/// The impact formula (plowApplyRule): `impacted` is queued at
/// moving.newx + min(d, impacted.x - moving.x) when that is beyond
/// impacted.newx (d: the rule's distance, 0 without a rule).
void apply_rule(RuleContext& ctx, const Edge& moving, const Edge& impacted, const PlowRule* rule);

/// Branch point of Q-LEGACY-100: whether the umbra rules (2, 3) apply
/// `rule`. ON: always; OFF: not when it is penumbra-only.
[[nodiscard]] bool umbra_rule_filter(const PlowRule& rule, bool magic_compat) noexcept;

/// Branch point of Q-LEGACY-102: the coordinates the inside sliver rule
/// tests a tile with. ON: its original [left, right]; OFF: its final
/// [trail, lead].
struct SliverSpan {
  db::Coord x0 = 0;
  db::Coord x1 = 0;
};
[[nodiscard]] SliverSpan inside_sliver_coords(const db::Rect& original, db::Coord trail, db::Coord lead,
                                              bool magic_compat) noexcept;

/// Whether a `l | b` edge breaks a rule of the current DRC style: some rule
/// of the pair has an ok-set without b (the illegal-edge rules).
[[nodiscard]] bool illegal_pair(const drc::RuleSet& drc, tech::TileType l, tech::TileType b) noexcept;

// The rules, in table order (rule numbers of "Plow search rules").
void clear_umbra(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> rules);          // 1
void umbra(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> rules);                // 2, 3
void penumbra_top(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> rules);         // 4, 5
void penumbra_bottom(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> rules);      // 6, 7
void fixed_penumbra_top(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> rules);    // 8
void fixed_penumbra_bottom(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> rules); // 9
void sliver_top(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> rules);           // 10, 11
void sliver_bottom(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> rules);        // 12, 13
void inside_sliver(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> rules);        // 14
void illegal_top(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> rules);          // 15
void illegal_bottom(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> rules);       // 16
void cover_top(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> rules);            // 17
void cover_bottom(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> rules);         // 18
void fixed_lhs(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> rules);            // 19
void fixed_rhs(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> rules);            // 20
void drag_stubs(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> rules);           // 21
void contact_lhs(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> rules);          // 22
void contact_rhs(RuleContext& ctx, const Edge& edge, std::span<const PlowRule> rules);          // 23

}  // namespace hefesto::plow
