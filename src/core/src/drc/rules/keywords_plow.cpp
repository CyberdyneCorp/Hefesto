// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The plowing client of the `drc` section (Magic's PlowDRCLine, a second
// client of the section): the `width`, `spacing`, `edge` and `edge4way`
// lines build the plowing width and spacing tables (capability plow,
// "Plowing rules derived from DRC"; openspec/changes/m12-plowing design D5,
// J3). Magic registers the client on the whole section, so every line is
// read whatever the DRC style or variant, and each rule parser repeats the
// type-name messages of DBTechNoisyNameMask; both are kept. Rules are
// prepended to their bin; StyleCompiler::finish runs PlowDRCFinal.
//
// Branch point plow::touching_illegal_outline (design D6 names it
// plow::tech::touching_illegal_outline; it lives in plow/tech/rules.hpp) (Q-LEGACY-101): the
// outline types of the forward rules of `spacing ... touching_illegal` are
// T(q) & B with magic-compat ON (Magic) and T(q) & A with it OFF.
//
// Ported from Magic VLSI 8.3.694 plow/PlowTech.c:180-640 (PlowDRCLine,
// plowWidthRule, plowSpacingRule, plowEdgeRule), Copyright (C) 1985, 1990
// Regents of the University of California (see THIRD_PARTY_NOTICES.md).
//
// Owner: PTECH (openspec/changes/m12-plowing design D3, D5).

#include <array>
#include <string_view>

#include "drc/rules/compiler.hpp"
#include "drc/rules/text_util.hpp"

namespace hefesto::drc::rules_detail {

namespace {

using plow::PlowRule;
namespace pf = plow::rule_flags;

constexpr std::size_t kWidthKey = 3;
constexpr std::size_t kSpacingKey = 2;

PlowRule plow_rule(std::int32_t dist, const tech::TypeMask& ltypes, const tech::TypeMask& oktypes, int plane,
                   std::uint8_t flags) {
  PlowRule rule;
  rule.dist = dist;
  rule.ltypes = ltypes;
  rule.oktypes = oktypes;
  rule.plane = static_cast<tech::PlaneId>(plane);
  rule.flags = flags;
  return rule;
}

}  // namespace

void StyleCompiler::plow_line(Tokens t) {
  // LookupStruct over {edge 8-9, edge4way 8-9, spacing 6, width 4}; the
  // DRC reader prints the errors of every other form.
  static constexpr std::array<std::string_view, 4> kPlowKeys = {"edge", "edge4way", "spacing", "width"};
  const int which = text::lookup(t[0], kPlowKeys);
  const std::size_t argc = t.size();
  if (which == static_cast<int>(kWidthKey) && argc == 4) {
    plow_width_line(t);
  } else if (which == static_cast<int>(kSpacingKey) && argc == 6) {
    plow_spacing_line(t);
  } else if ((which == 0 || which == 1) && (argc == 8 || argc == 9)) {
    plow_edge_line(t);
  }
}

// plowWidthRule: `width layers distance why`.
void StyleCompiler::plow_width_line(Tokens t) {
  const std::int32_t distance = text::c_atoi(t[2]);
  const Names n = names(t[1]);
  const tech::PlaneMask pmask = coincident(n.types, n.planes);
  if (pmask == 0) {
    return;
  }
  const int plane = lowest(pmask);
  const tech::TypeMask outside = ~n.types & plane_types(plane);
  const PlowRule rule = plow_rule(distance, outside, n.types, plane, pf::kWidth);
  for (const tech::TileType i : members(outside)) {
    for (const tech::TileType j : members(n.types)) {
      if (same_plane(i, j) != 0) {
        plow_.prepend_width(i, j, rule);
      }
    }
  }
}

// plowSpacingRule: `spacing layers1 layers2 distance adjacency why`.
void StyleCompiler::plow_spacing_line(Tokens t) {
  const std::int32_t distance = text::c_atoi(t[3]);
  const Names n1 = names(t[1]);
  tech::PlaneMask planes1 = coincident(n1.types, n1.planes);
  const Names n2 = names(t[2]);
  tech::PlaneMask planes2 = coincident(n2.types, n2.planes);
  if (planes1 == 0 || planes2 == 0) {
    return;
  }
  const std::string& adjacency = t[4];
  if (adjacency == "touching_ok") {
    // Everything must fall in one plane; R = the types in neither set.
    if (planes1 != planes2) {
      return;
    }
    planes1 = planes2 = tech::plane_bit(static_cast<tech::PlaneId>(lowest(planes1)));
    const tech::TypeMask set_r = ~n1.types & ~n2.types;
    plow_spacing_rules(n1, n2, planes1, planes2, set_r, set_r, distance, false);
  } else if (adjacency == "touching_illegal") {
    plow_spacing_rules(n1, n2, planes1, planes2, ~n1.types, ~n2.types, distance, true);
  }
}

void StyleCompiler::plow_spacing_rules(const Names& n1, const Names& n2, tech::PlaneMask planes1,
                                       tech::PlaneMask planes2, const tech::TypeMask& set_r,
                                       const tech::TypeMask& set_r_reverse, std::int32_t distance,
                                       bool touching_illegal) {
  const PlowSpacing forward{n1.types, n2.types, set_r_reverse, planes2, distance, touching_illegal, true};
  const PlowSpacing reverse{n1.types, n2.types, set_r_reverse, planes1, distance, touching_illegal, false};
  const bool same_sets = n1.types == n2.types;
  for (tech::TileType i = 0; i < type_count(); ++i) {
    for (tech::TileType j = 0; j < type_count(); ++j) {
      if (i == j || same_plane(i, j) == 0) {
        continue;
      }
      if (n1.types.test(i) && set_r.test(j)) {
        plow_spacing_bins(i, j, forward);
      }
      if (!same_sets && n2.types.test(i) && set_r_reverse.test(j)) {
        plow_spacing_bins(i, j, reverse);
      }
    }
  }
}

// One rule per check plane of `s.planes` in bin (i, j): ok-types T(q) minus
// the other set, outline types T(q) & ~R' (forward touching_illegal: the
// Q-LEGACY-101 branch).
void StyleCompiler::plow_spacing_bins(tech::TileType i, tech::TileType j, const PlowSpacing& s) {
  const tech::TypeMask& away = s.forward ? s.set2 : s.set1;
  for (int q = tech::kFirstUserPlane; q < plane_count(); ++q) {
    if ((s.planes & tech::plane_bit(static_cast<tech::PlaneId>(q))) == 0) {
      continue;
    }
    const tech::TypeMask t_q = plane_types(q);
    const tech::TypeMask ltypes = s.forward && s.touching_illegal
                                      ? plow::touching_illegal_outline(t_q, s.set1, s.set2, compat_.magic_compat)
                                      : t_q & ~s.set_r_reverse;
    plow_.prepend_spacing(i, j, plow_rule(s.distance, ltypes, t_q & ~away, q, 0));
  }
}

// plowEdgeRule: `edge|edge4way layers1 layers2 dist OKtypes cornerTypes
// cornerDist why [plane]`. An edge rule is a spacing rule of distance
// max(dist, cornerDist), plus a penumbra-only rule when the corner types
// differ from layers2; edge4way adds the edge-back approximation.
void StyleCompiler::plow_edge_line(Tokens t) {
  const std::int32_t distance = std::max(text::c_atoi(t[3]), text::c_atoi(t[6]));
  const bool four_way = t[0] == "edge4way";
  const Names n1 = names(t[1]);
  const tech::PlaneMask planes1 = coincident(n1.types, n1.planes);
  const Names n2 = names(t[2]);
  const tech::PlaneMask planes2 = coincident(n2.types, n2.planes);
  if (planes1 == 0 || planes2 == 0 || planes1 != planes2) {
    return;
  }
  const Names corner = names(t[5]);
  const tech::PlaneMask cmask = coincident(corner.types, corner.planes);
  if (cmask == 0) {
    return;
  }
  const int edge_plane = lowest(cmask);
  const int check_plane = t.size() == 9 ? tech::name_plane(data_, t[8]) : edge_plane;
  if (check_plane < 0) {
    return;
  }
  const Names ok = names(t[4]);
  if (coincident(ok.types, ok.planes) == 0) {
    return;
  }
  const bool penumbra_only = n2.types != corner.types;
  const tech::TypeMask left = ~corner.types & plane_types(edge_plane);
  const tech::TypeMask right = ~n2.types & plane_types(edge_plane);
  const std::uint8_t flags = four_way ? pf::kEdge4way : pf::kEdge;
  for (const tech::TileType i : members(n1.types)) {
    for (tech::TileType j = 0; j < type_count(); ++j) {
      if (n2.types.test(j)) {
        plow_.prepend_spacing(i, j, plow_rule(distance, left, ok.types, check_plane, flags));
      }
      if (penumbra_only && corner.types.test(j)) {
        plow_.prepend_spacing(i, j, plow_rule(distance, right, ok.types, check_plane, flags | pf::kPenumbraOnly));
      }
    }
  }
  if (four_way) {
    plow_edge4way_back(n1.types, ok.types, edge_plane, check_plane, distance, flags);
  }
}

// The backward approximation of an edge4way rule: for each t not in
// OKTypes on the check plane and each OK type, a forward rule with outline
// types {t} and ok-types ~layers1 on the edge plane.
void StyleCompiler::plow_edge4way_back(const tech::TypeMask& set1, const tech::TypeMask& ok, int edge_plane,
                                       int check_plane, std::int32_t distance, std::uint8_t flags) {
  const tech::TypeMask left = ~ok & plane_types(check_plane);
  const tech::TypeMask set_ok = ~set1 & plane_types(edge_plane);
  for (const tech::TileType i : members(left)) {
    for (const tech::TileType j : members(ok)) {
      plow_.prepend_spacing(i, j, plow_rule(distance, tech::TypeMask::of(i), set_ok, edge_plane,
                                            static_cast<std::uint8_t>(flags | pf::kEdgeBack)));
    }
  }
}

}  // namespace hefesto::drc::rules_detail
