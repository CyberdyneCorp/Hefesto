// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The plow search rules 1-23 (capability plow, "Plow search rules",
// "Umbra rules", "Penumbra rules", "Fixed-RHS penumbra rules", "Sliver
// rules", "Inside sliver rule", "Illegal edge rules", "Covered, fixed,
// drag and contact rules"; m12-plowing tasks.md 7.1-7.3): the rule table,
// the impact formula, and each rule on the scenarios of the spec, with the
// Q-LEGACY-100 and Q-LEGACY-102 branches in both magic-compat modes.
// Owner: ENGINE.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/plow/rules/rules.hpp"
#include "scene_fixture.hpp"

namespace db = hefesto::db;
namespace plow = hefesto::plow;
namespace tech = hefesto::tech;
using db::Rect;
using plow::Edge;
using plow::test::Scene;

#define SEARCH_TAGS "[cap:plow][req:Plow search rules]"
#define UMBRA_TAGS "[cap:plow][req:Umbra rules]"
#define PENUMBRA_TAGS "[cap:plow][req:Penumbra rules]"
#define FIXED_PEN_TAGS "[cap:plow][req:Fixed-RHS penumbra rules]"
#define SLIVER_TAGS "[cap:plow][req:Sliver rules]"
#define INSLIVER_TAGS "[cap:plow][req:Inside sliver rule]"
#define ILLEGAL_TAGS "[cap:plow][req:Illegal edge rules]"
#define COVER_TAGS "[cap:plow][req:Covered, fixed, drag and contact rules]"

namespace {

constexpr std::string_view kSpacing3 = "    spacing metal1 metal1 3 touching_ok \"s\"\n";

std::vector<std::string> names(const std::vector<plow::RuleEntry>& table) {
  std::vector<std::string> out;
  for (const auto& e : table) {
    out.emplace_back(e.name);
  }
  return out;
}

}  // namespace

TEST_CASE("Rule table lists rules 1-23 in order", SEARCH_TAGS) {
  Scene s("    fixed nfet\n    covered nfet\n    drag nfet\n", "    width metal1 3 \"w\"\n" + std::string{kSpacing3},
          {{"metal1", Rect{0, 0, 3, 10}}});
  const auto n = names(s.table);
  REQUIRE(n.size() == 23);
  CHECK(n.front() == "clear umbra");
  CHECK(n[1] == "umbra width");
  CHECK(n[13] == "inside slivers");
  CHECK(n.back() == "RHS is contact");
  // Width-bin sides: (space | m2c) | metal1; spacing: metal1 | (space, m2c).
  CHECK(s.table[1].ltypes.test(tech::kSpace));
  CHECK(s.table[1].rtypes.test(s.t.type("metal1")));
  CHECK(!s.table[1].rtypes.test(tech::kSpace));
  CHECK(s.table[2].ltypes.test(s.t.type("metal1")));
  // Rule 8 runs for a fixed RHS; rule 21 for a non-drag, non-space LHS.
  CHECK(s.table[7].rtypes.test(s.t.type("nfet")));
  CHECK(!s.table[20].ltypes.test(tech::kSpace));
  CHECK(!s.table[20].ltypes.test(s.t.type("nfet")));
  // Contacts are fixed and couple planes (rules 19, 22, 23).
  CHECK(s.table[18].ltypes.test(s.t.type("m2c")));
  CHECK(s.table[21].ltypes.test(s.t.type("m2c")));
}

TEST_CASE("Spacing preserved, not increased", SEARCH_TAGS) {
  Scene s({}, kSpacing3, {{"metal1", Rect{0, 0, 3, 10}}, {"metal1", Rect{5, 0, 8, 10}}});
  auto ctx = s.context();
  const Edge e = s.edge("metal1", 3, 0, 10, 10, "metal1", "space");
  plow::umbra(ctx, e, s.rules->plow_rules()->spacing(e.ltype, e.rtype));
  REQUIRE(s.queued.size() == 1);
  CHECK(s.has(5, 0, 10, 12));
}

TEST_CASE("Impact formula queues only edges not yet far enough", SEARCH_TAGS) {
  Scene s({}, kSpacing3, {{"metal1", Rect{0, 0, 3, 10}}});
  auto ctx = s.context();
  const Edge moving = s.edge("metal1", 3, 0, 10, 10, "metal1", "space");
  Edge impacted = s.edge("metal1", 20, 0, 10, 20, "space", "metal1");
  plow::apply_rule(ctx, moving, impacted, nullptr);  // 10 + min(0, 17) = 10 <= 20
  CHECK(s.queued.empty());
  const plow::PlowRule& rule = s.rules->plow_rules()->spacing(moving.ltype, moving.rtype).front();
  impacted.newx = impacted.x;
  plow::apply_rule(ctx, moving, impacted, &rule);  // 10 + min(3, 17) = 13 <= 20
  CHECK(s.queued.empty());
  impacted.x = impacted.newx = 4;
  plow::apply_rule(ctx, moving, impacted, &rule);  // 10 + min(3, 1) = 11 > 4
  REQUIRE(s.queued.size() == 1);
  CHECK(s.queued[0].newx == 11);
}

TEST_CASE("Clear umbra pushes what is swept on the same plane", UMBRA_TAGS) {
  Scene s({}, {}, {{"metal1", Rect{10, 0, 13, 10}}, {"poly", Rect{15, 0, 17, 10}}});
  auto ctx = s.context();
  plow::clear_umbra(ctx, s.edge("metal1", 10, 0, 10, 20, "space", "metal1"), {});
  REQUIRE(s.queued.size() == 1);
  CHECK(s.has(13, 0, 10, 20));
  CHECK(s.queued[0].plane == s.t.plane("metal1"));
}

TEST_CASE("Penumbra-only rule in the umbra by mode", UMBRA_TAGS) {
  // `edge poly ndiff 4 ndiff nfet 4`: its corner types (nfet) differ from
  // its right types (ndiff), so bin S[poly][nfet] holds a penumbra-only
  // rule of distance 4 with ok-types {ndiff}; poly, not an ok-type, lies 2
  // right of the moving poly | nfet edge, inside the umbra.
  for (const bool compat : {true, false}) {
    CAPTURE(compat);
    Scene s({}, "    edge poly ndiff 4 ndiff nfet 4 \"e\"\n",
            {{"poly", Rect{0, 0, 3, 10}}, {"nfet", Rect{3, 0, 5, 10}}, {"poly", Rect{5, 0, 8, 10}}}, compat);
    const auto& bin = s.rules->plow_rules()->spacing(s.t.type("poly"), s.t.type("nfet"));
    REQUIRE(bin.size() == 1);
    REQUIRE(bin[0].has(plow::rule_flags::kPenumbraOnly));
    CHECK(plow::umbra_rule_filter(bin[0], compat) == compat);
    auto ctx = s.context();
    plow::umbra(ctx, s.edge("active", 3, 0, 10, 10, "poly", "nfet"), bin);
    if (compat) {
      REQUIRE(s.queued.size() == 1);
      CHECK(s.has(5, 0, 10, 12));
    } else {
      CHECK(s.queued.empty());
    }
  }
}

TEST_CASE("Diagonal neighbour inside the top penumbra", PENUMBRA_TAGS) {
  Scene s({}, kSpacing3, {{"metal1", Rect{0, 0, 3, 10}}, {"metal1", Rect{5, 11, 8, 20}}});
  auto ctx = s.context();
  const Edge e = s.edge("metal1", 3, 0, 10, 10, "metal1", "space");
  plow::penumbra_top(ctx, e, s.rules->plow_rules()->spacing(e.ltype, e.rtype));
  REQUIRE(s.queued.size() == 1);
  CHECK(s.has(5, 11, 13, 12));
}

TEST_CASE("Diagonal neighbour inside the bottom penumbra", PENUMBRA_TAGS) {
  // The mirror image below the edge.
  Scene s({}, kSpacing3, {{"metal1", Rect{0, 10, 3, 20}}, {"metal1", Rect{5, 0, 8, 9}}});
  auto ctx = s.context();
  const Edge e = s.edge("metal1", 3, 10, 20, 10, "metal1", "space");
  plow::penumbra_bottom(ctx, e, s.rules->plow_rules()->spacing(e.ltype, e.rtype));
  REQUIRE(s.queued.size() == 1);
  CHECK(s.has(5, 7, 9, 12));
}

TEST_CASE("Material above the LHS of a moving fixed type", FIXED_PEN_TAGS) {
  Scene s("    fixed nfet\n", "    spacing ndiff ndiff,nfet 3 touching_ok \"s\"\n",
          {{"ndiff", Rect{0, 0, 8, 4}}, {"nfet", Rect{8, 0, 12, 4}}, {"ndiff", Rect{11, 6, 20, 9}}});
  const auto& tables = *s.rules->plow_rules();
  REQUIRE(tables.spacing(s.t.type("ndiff"), s.t.type("nfet")).empty());
  REQUIRE(tables.spacing(s.t.type("ndiff"), tech::kSpace).size() == 1);
  auto ctx = s.context();
  const Edge e = s.edge("active", 8, 0, 4, 13, "ndiff", "nfet");
  plow::apply_search_rules(ctx, std::span<const plow::RuleEntry>(s.table).subspan(7, 1), e);
  REQUIRE(s.queued.size() == 1);
  CHECK(s.has(11, 6, 7, 13));
}

TEST_CASE("Fixed-RHS penumbra rule skipped when spacing rules apply", FIXED_PEN_TAGS) {
  Scene s("    fixed nfet\n", "    spacing ndiff nfet 3 touching_illegal \"s\"\n",
          {{"ndiff", Rect{0, 0, 8, 4}}, {"nfet", Rect{8, 0, 12, 4}}, {"ndiff", Rect{11, 6, 20, 9}}});
  REQUIRE(!s.rules->plow_rules()->spacing(s.t.type("ndiff"), s.t.type("nfet")).empty());
  auto ctx = s.context();
  plow::apply_search_rules(ctx, std::span<const plow::RuleEntry>(s.table).subspan(7, 2),
                           s.edge("active", 8, 0, 4, 13, "ndiff", "nfet"));
  CHECK(s.queued.empty());
}

TEST_CASE("No sliver when the outline goes straight up", SLIVER_TAGS) {
  Scene s({}, "    width metal1 3 \"w\"\n", {{"metal1", Rect{5, 11, 8, 20}}});
  auto ctx = s.context();
  const Edge e = s.edge("metal1", 5, 11, 13, 12, "space", "metal1");
  plow::sliver_top(ctx, e, s.rules->plow_rules()->width(e.ltype, e.rtype));
  CHECK(s.queued.empty());
}

TEST_CASE("A step above the edge would become a sliver", SLIVER_TAGS) {
  // The left edge of the lower metal1 moves from 10 to 15; the upper step
  // (12..20, 10..12) would leave metal1 12..15 two units high: its left
  // edge is queued to 15.
  Scene s({}, "    width metal1 3 \"w\"\n", {{"metal1", Rect{10, 0, 20, 10}}, {"metal1", Rect{12, 10, 20, 12}}});
  auto ctx = s.context();
  const Edge e = s.edge("metal1", 10, 0, 10, 15, "space", "metal1");
  plow::sliver_top(ctx, e, s.rules->plow_rules()->width(e.ltype, e.rtype));
  REQUIRE(s.queued.size() == 1);
  CHECK(s.has(12, 10, 12, 15));
  CHECK(s.queued[0].ltype == tech::kSpace);
  CHECK(s.queued[0].rtype == s.t.type("metal1"));
}

TEST_CASE("A step below the edge would become a sliver", SLIVER_TAGS) {
  Scene s({}, "    width metal1 3 \"w\"\n", {{"metal1", Rect{10, 2, 20, 12}}, {"metal1", Rect{12, 0, 20, 2}}});
  auto ctx = s.context();
  const Edge e = s.edge("metal1", 10, 2, 12, 15, "space", "metal1");
  plow::sliver_bottom(ctx, e, s.rules->plow_rules()->width(e.ltype, e.rtype));
  REQUIRE(s.queued.size() == 1);
  CHECK(s.has(12, 0, 2, 15));
}

TEST_CASE("Sliver rules need a maxDist for the LHS", SLIVER_TAGS) {
  Scene s({}, "    width metal1 3 \"w\"\n", {{"metal1", Rect{10, 0, 20, 10}}, {"metal1", Rect{12, 10, 20, 12}}});
  REQUIRE(s.rules->plow_rules()->max_dist(s.t.type("metal1")) == 0);
  auto ctx = s.context();
  const Edge e = s.edge("metal1", 20, 0, 10, 25, "metal1", "space");
  plow::sliver_top(ctx, e, s.rules->plow_rules()->width(tech::kSpace, s.t.type("metal1")));
  CHECK(s.queued.empty());
}

TEST_CASE("Tall initial edge is exempt", INSLIVER_TAGS) {
  Scene s({}, "    spacing metal1 metal1 6 touching_ok \"s\"\n",
          {{"metal1", Rect{0, 12, 30, 14}}, {"metal1", Rect{10, 0, 15, 10}}, {"metal1", Rect{12, -8, 15, -6}}});
  REQUIRE(s.halo() == 6);
  auto ctx = s.context();
  plow::inside_sliver(ctx, s.edge("metal1", 10, 0, 10, 20, "space", "metal1", plow::kEdgeInitial), {});
  CHECK(s.queued.empty());
}

TEST_CASE("Inside sliver rule needs an initial edge", INSLIVER_TAGS) {
  Scene s({}, "    spacing metal1 metal1 6 touching_ok \"s\"\n",
          {{"metal1", Rect{0, 12, 30, 14}}, {"metal1", Rect{10, 10, 15, 12}}, {"metal1", Rect{12, 6, 15, 8}}});
  auto ctx = s.context();
  const Edge e = s.edge("metal1", 10, 10, 12, 20, "space", "metal1");
  plow::inside_sliver(ctx, e, {});
  CHECK(s.queued.empty());
  Edge initial = e;
  initial.flags = plow::kEdgeInitial;
  plow::inside_sliver(ctx, initial, {});
  CHECK(s.has(12, 6, 8, 20));  // the metal1 below, within 6 of the moving LHS
}

TEST_CASE("Moved tile seen only with magic-compat OFF", INSLIVER_TAGS) {
  // T' = metal1 (2,6)-(5,8) has moved to 12..15; the search area of the
  // top case is X x Y = [10, 20] x [6, 10].
  for (const bool compat : {true, false}) {
    CAPTURE(compat);
    Scene s({}, "    spacing metal1 metal1 6 touching_ok \"s\"\n",
            {{"metal1", Rect{0, 12, 30, 14}}, {"metal1", Rect{10, 10, 15, 12}}, {"metal1", Rect{2, 6, 5, 8}}},
            compat);
    s.planes->move_edge(s.edge("metal1", 5, 6, 8, 15, "metal1", "space"));
    s.planes->move_edge(s.edge("metal1", 2, 6, 8, 12, "space", "metal1"));
    const auto span = plow::inside_sliver_coords(Rect{2, 6, 5, 8}, 12, 15, compat);
    CHECK(span.x0 == (compat ? 2 : 12));
    auto ctx = s.context();
    plow::inside_sliver(ctx, s.edge("metal1", 10, 10, 12, 20, "space", "metal1", plow::kEdgeInitial), {});
    CHECK(s.has(2, 6, 8, 20) == !compat);
  }
}

TEST_CASE("Legal neighbour is ignored", ILLEGAL_TAGS) {
  Scene s({}, {}, {{"poly", Rect{5, 0, 10, 4}}, {"nfet", Rect{5, 4, 10, 8}}, {"ndiff", Rect{10, 4, 20, 8}}});
  auto ctx = s.context();
  plow::illegal_top(ctx, s.edge("active", 10, 0, 4, 15, "poly", "space"), {});
  CHECK(s.queued.empty());
}

TEST_CASE("Illegal neighbour is pushed ahead of the LHS", ILLEGAL_TAGS) {
  // poly may not touch ndiff; as the poly | space edge slides right under
  // the ndiff, the nfet | ndiff edge above it is queued up to the spacing
  // of poly from ndiff (2).
  Scene s({}, "    spacing poly ndiff 2 touching_illegal \"s\"\n",
          {{"poly", Rect{5, 0, 10, 4}}, {"nfet", Rect{5, 4, 10, 8}}, {"ndiff", Rect{10, 4, 20, 8}}});
  REQUIRE(plow::illegal_pair(*s.rules, s.t.type("poly"), s.t.type("ndiff")));
  REQUIRE(!plow::illegal_pair(*s.rules, s.t.type("poly"), s.t.type("nfet")));
  auto ctx = s.context();
  plow::illegal_top(ctx, s.edge("active", 10, 0, 4, 15, "poly", "space"), {});
  REQUIRE(s.queued.size() == 1);
  CHECK(s.has(10, 4, 6, 15));
  CHECK(s.queued[0].ltype == s.t.type("nfet"));
  CHECK(s.queued[0].rtype == s.t.type("ndiff"));
}

TEST_CASE("Existing illegal contact is left alone", ILLEGAL_TAGS) {
  Scene s({}, "    spacing poly ndiff 2 touching_illegal \"s\"\n",
          {{"poly", Rect{5, 0, 10, 4}}, {"ndiff", Rect{8, 4, 20, 8}}});
  auto ctx = s.context();
  plow::illegal_top(ctx, s.edge("active", 10, 0, 4, 15, "poly", "space"), {});
  CHECK(s.queued.empty());
}

TEST_CASE("Covered gate drags its poly", COVER_TAGS) {
  Scene s("    covered nfet\n", "    width poly 2 \"w\"\n",
          {{"nfet", Rect{8, 0, 10, 4}}, {"ndiff", Rect{10, 0, 20, 4}}, {"poly", Rect{8, 4, 10, 6}}});
  auto ctx = s.context();
  plow::cover_top(ctx, s.edge("active", 10, 0, 4, 15, "nfet", "ndiff"), {});
  REQUIRE(s.queued.size() == 1);
  CHECK(s.has(10, 4, 6, 15));
  CHECK(s.queued[0].ltype == s.t.type("poly"));
}

TEST_CASE("Covered gate drags its poly below", COVER_TAGS) {
  Scene s("    covered nfet\n", "    width poly 2 \"w\"\n",
          {{"nfet", Rect{8, 2, 10, 6}}, {"ndiff", Rect{10, 2, 20, 6}}, {"poly", Rect{8, 0, 10, 2}}});
  auto ctx = s.context();
  plow::cover_bottom(ctx, s.edge("active", 10, 2, 6, 15, "nfet", "ndiff"), {});
  REQUIRE(s.queued.size() == 1);
  CHECK(s.has(10, 0, 2, 15));
}

TEST_CASE("Drag stub", COVER_TAGS) {
  Scene s("    drag nfet\n", "    width poly 2 \"w\"\n", {{"poly", Rect{6, 0, 8, 4}}, {"nfet", Rect{8, 0, 12, 4}}});
  REQUIRE(s.halo() >= 2);
  auto ctx = s.context();
  plow::drag_stubs(ctx, s.edge("active", 8, 0, 4, 13, "poly", "nfet"), {});
  REQUIRE(s.queued.size() == 1);
  CHECK(s.has(6, 0, 4, 11));
}

TEST_CASE("Wide stub is not dragged", COVER_TAGS) {
  Scene s("    drag nfet\n", "    width poly 2 \"w\"\n", {{"poly", Rect{5, 0, 8, 4}}, {"nfet", Rect{8, 0, 12, 4}}});
  auto ctx = s.context();
  plow::drag_stubs(ctx, s.edge("active", 8, 0, 4, 13, "poly", "nfet"), {});
  CHECK(s.queued.empty());
}

TEST_CASE("Fixed tiles move as a whole", COVER_TAGS) {
  // An nfet whose left edge moves drags its right edge by the same amount,
  // and so does a fixed tile on top of it.
  Scene s("    fixed nfet,ndiff\n", {}, {{"nfet", Rect{8, 0, 12, 4}}, {"ndiff", Rect{9, 4, 11, 6}}});
  auto ctx = s.context();
  plow::fixed_rhs(ctx, s.edge("active", 8, 0, 4, 13, "space", "nfet"), {});
  CHECK(s.has(12, 0, 4, 17));
  CHECK(s.has(9, 4, 6, 14));
}

TEST_CASE("Contact couples planes", COVER_TAGS) {
  // Rule 19 (LHS fixed) moves the contact's left edge with its right one;
  // rule 22 (LHS contact) moves the same edge on the metal2 plane.
  Scene s("    fixed m2c\n", {}, {{"m2c", Rect{10, 0, 14, 4}}});
  auto ctx = s.context();
  const Edge e = s.edge("metal1", 14, 0, 4, 20, "m2c", "space");
  plow::fixed_lhs(ctx, e, {});
  REQUIRE(s.queued.size() == 1);
  CHECK(s.has(10, 0, 4, 16));
  CHECK(s.queued[0].plane == s.t.plane("metal1"));
  plow::contact_lhs(ctx, e, {});
  REQUIRE(s.queued.size() == 2);
  CHECK(s.queued[1].plane == s.t.plane("metal2"));
  CHECK(s.has(14, 0, 4, 20));
}

TEST_CASE("Rules apply through the table by the edge's types", SEARCH_TAGS) {
  // A space | metal1 edge: clear umbra runs, the spacing rules (metal1 on
  // the LHS) do not.
  Scene s({}, kSpacing3, {{"metal1", Rect{10, 0, 13, 10}}, {"metal1", Rect{15, 0, 18, 10}}});
  auto ctx = s.context();
  plow::apply_search_rules(ctx, s.table, s.edge("metal1", 10, 0, 10, 20, "space", "metal1"));
  CHECK(s.has(13, 0, 10, 20));
  CHECK(s.count_at(15) == 0);
}
