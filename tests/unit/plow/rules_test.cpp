// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The plowing rule tables derived from the DRC section (capability plow,
// "Plowing rules derived from DRC"; m12-plowing tasks.md 4.2, 4.3): the
// width, spacing and edge/edge4way builders, the Q-LEGACY-101 branch of
// touching_illegal, bin reduction with all five flags, maxDist, and the
// rescale with remainder tracking (Q-LEGACY-153 for maxDist and the style
// scale factor, Q-LEGACY-154 for the lines of other styles).
// Owner: PTECH.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <vector>

#include "hefesto/plow/tech/rules.hpp"
#include "plow_fixture.hpp"

namespace plow = hefesto::plow;
namespace tech = hefesto::tech;
namespace pf = plow::rule_flags;
using plow::PlowRule;
using plow::test::Loaded;
using plow::test::plow_tech;

#define RULES_TAGS "[cap:plow][req:Plowing rules derived from DRC]"

namespace {

std::size_t count_flags(const std::vector<PlowRule>& bin, std::uint8_t flags) {
  return static_cast<std::size_t>(
      std::count_if(bin.begin(), bin.end(), [&](const PlowRule& r) { return r.flags == flags; }));
}

}  // namespace

TEST_CASE("Width rule bin", RULES_TAGS) {
  const Loaded t = plow_tech({}, "    width metal1 3 \"metal1 width\"\n");
  REQUIRE(t.ok());
  const auto rules = plow::test::compile(*t.tech, true);
  const plow::PlowRuleTables& p = *rules->plow_rules();
  const auto& bin = p.width(tech::kSpace, t.type("metal1"));
  REQUIRE(bin.size() == 1);
  CHECK(bin[0].dist == 3);
  CHECK(bin[0].oktypes == t.mask({"metal1"}));
  CHECK(bin[0].ltypes == (t.mask({"m2c"}) | tech::TypeMask::of(tech::kSpace)));
  CHECK(bin[0].plane == t.plane("metal1"));
  CHECK(bin[0].flags == pf::kWidth);
  CHECK(p.width(t.type("m2c"), t.type("metal1")).size() == 1);
  CHECK(p.width(t.type("metal1"), tech::kSpace).empty());
  CHECK(p.max_dist(tech::kSpace) == 3);
  CHECK(p.max_dist(t.type("metal1")) == 0);
}

TEST_CASE("Duplicate rules collapse", RULES_TAGS) {
  const Loaded t = plow_tech({}, "    spacing metal1 metal1 3 touching_ok \"a\"\n    spacing metal1 metal1 3 touching_ok \"b\"\n");
  REQUIRE(t.ok());
  const auto rules = plow::test::compile(*t.tech, true);
  const auto& bin = rules->plow_rules()->spacing(t.type("metal1"), tech::kSpace);
  REQUIRE(bin.size() == 1);
  CHECK(bin[0].dist == 3);
  CHECK(bin[0].flags == 0);
  CHECK(bin[0].ltypes == t.mask({"metal1"}));
  CHECK(bin[0].oktypes == (t.mask({"m2c"}) | tech::TypeMask::of(tech::kSpace)));
}

TEST_CASE("Edge rule kept beside an equal spacing rule", RULES_TAGS) {
  // On the active plane: the edge rule's main rule in bin (poly, ndiff) has
  // the spacing rule's distance, plane, outline types {poly} and ok-types
  // {space, ndiff, nfet}; only the origin flag differs (Q-LEGACY-61).
  const Loaded t = plow_tech({}, "    spacing poly poly 3 touching_ok \"s\"\n"
                                 "    edge poly ndiff 3 space,ndiff,nfet space,ndiff,nfet 3 \"e\"\n");
  REQUIRE(t.ok());
  const auto rules = plow::test::compile(*t.tech, true);
  const auto& bin = rules->plow_rules()->spacing(t.type("poly"), t.type("ndiff"));
  CHECK(count_flags(bin, 0) == 1);
  CHECK(count_flags(bin, pf::kEdge) == 1);
  const auto spacing = std::find_if(bin.begin(), bin.end(), [](const PlowRule& r) { return r.flags == 0; });
  const auto edge = std::find_if(bin.begin(), bin.end(), [](const PlowRule& r) { return r.flags == pf::kEdge; });
  REQUIRE(spacing != bin.end());
  REQUIRE(edge != bin.end());
  CHECK(spacing->dist == edge->dist);
  CHECK(spacing->plane == edge->plane);
  CHECK(spacing->ltypes == edge->ltypes);
  CHECK(spacing->oktypes == edge->oktypes);
  CHECK(edge->ltypes == t.mask({"poly"}));
  // The corner types differ from layers2 {ndiff}: a penumbra-only rule with
  // outline types T(p) \ B.
  REQUIRE(count_flags(bin, pf::kEdge | pf::kPenumbraOnly) == 1);
}

TEST_CASE("touching_illegal outline types by mode", RULES_TAGS) {
  // spacing metal1 m2c: B = {m2c} lies on metal1 and metal2, so the forward
  // rules of bin (metal1, space) are one per plane of P(B).
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    const Loaded t = plow_tech({}, "    spacing metal1 m2c 2 touching_illegal \"x\"\n", compat);
    REQUIRE(t.ok());
    const auto rules = plow::test::compile(*t.tech, compat);
    const auto& bin = rules->plow_rules()->spacing(t.type("metal1"), tech::kSpace);
    const auto on_m1 = std::find_if(bin.begin(), bin.end(), [&](const PlowRule& r) { return r.plane == t.plane("metal1"); });
    REQUIRE(on_m1 != bin.end());
    CHECK(on_m1->oktypes == (t.mask({"metal1"}) | tech::TypeMask::of(tech::kSpace)));
    CHECK(on_m1->ltypes == (compat ? t.mask({"m2c"}) : t.mask({"metal1"})));
    CHECK(plow::touching_illegal_outline(t.tech->plane_types(t.plane("metal1")), t.mask({"metal1"}),
                                         t.mask({"m2c"}), compat) == on_m1->ltypes);
  }
}

TEST_CASE("edge4way adds the edge-back rules", RULES_TAGS) {
  const Loaded t = plow_tech({}, "    edge4way poly ndiff 2 ndiff ndiff 2 \"e4\"\n");
  REQUIRE(t.ok());
  const auto rules = plow::test::compile(*t.tech, true);
  const plow::PlowRuleTables& p = *rules->plow_rules();
  // For t in T(pc) \ OK = {space, poly, nfet} and j in OK = {ndiff}:
  // outline types {t}, ok-types T(p0) \ A.
  const auto& back = p.spacing(t.type("nfet"), t.type("ndiff"));
  REQUIRE(back.size() == 1);
  CHECK(back[0].flags == (pf::kEdge4way | pf::kEdgeBack));
  CHECK(back[0].ltypes == t.mask({"nfet"}));
  CHECK(back[0].oktypes == (t.mask({"ndiff", "nfet"}) | tech::TypeMask::of(tech::kSpace)));
  CHECK(p.spacing(t.type("poly"), t.type("ndiff")).size() == 2);  // the main rule and an edge-back rule
}

TEST_CASE("bin reduction keeps the head-first deletion order", RULES_TAGS) {
  PlowRule a;
  a.dist = 3;
  a.oktypes = tech::TypeMask::of(1);
  PlowRule b = a;  // identical: the earlier one (a) is deleted
  PlowRule wider = a;
  wider.dist = 5;
  wider.oktypes.set(2);  // more permissive ok-types
  std::vector<PlowRule> bin{a, b, wider};
  plow::reduce_bin(bin);
  // a is covered by b (same distance, same OK) and deleted; b is not covered
  // by `wider` (wider.OK is not a subset of b.OK); `wider` is covered by
  // nothing (no rule with distance >= 5).
  REQUIRE(bin.size() == 2);
  CHECK(bin[0] == b);
  CHECK(bin[1] == wider);
}

TEST_CASE("plow distances rescale reversibly", RULES_TAGS) {
  PlowRule rule;
  rule.dist = 3;
  plow::scale_down(rule, 2);  // 3 / 2 = 1 rem 1 -> 2
  CHECK(rule.dist == 2);
  CHECK(rule.mod == 1);
  plow::scale_up(rule, 2);  // (2 - 1) * 2 + 1 = 3
  CHECK(rule.dist == 3);
  CHECK(rule.mod == 0);
  PlowRule zero;
  plow::scale_down(zero, 4);
  CHECK(zero.dist == 0);
}

TEST_CASE("plow rules follow a grid rescale and back", RULES_TAGS) {
  const Loaded t = plow_tech({}, "    width metal1 3 \"w\"\n");
  REQUIRE(t.ok());
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    const auto rules = plow::test::compile(*t.tech, compat);
    // scalegrid 1 2: two internal units per lambda (DRCTechScale(1, 2)).
    const auto doubled = hefesto::drc::rescale(*rules, 1, 2, plow::test::compat_mode(compat));
    CHECK(doubled->plow_rules()->width(tech::kSpace, t.type("metal1"))[0].dist == 6);
    CHECK(doubled->plow_rules()->max_dist(tech::kSpace) == 6);
    const auto back = hefesto::drc::rescale(*doubled, 2, 1, plow::test::compat_mode(compat));
    CHECK(back->plow_rules()->width(tech::kSpace, t.type("metal1"))[0].dist == 3);
    // Q-LEGACY-153: Magic multiplies maxDist by the new absolute factor
    // (1/1 here), so it stays 6; OFF recomputes it from the rules.
    CHECK(back->plow_rules()->max_dist(tech::kSpace) == (compat ? 6 : 3));
  }
}

TEST_CASE("plow rules and the style scale factor by mode", RULES_TAGS) {
  // Q-LEGACY-153: Magic leaves plow distances in tech-file units although
  // the style's DRC distances are divided by its scalefactor.
  const Loaded t = plow_tech({}, "    scalefactor 10\n    width metal1 25 \"w\"\n");
  REQUIRE(t.ok());
  CHECK(plow::test::compile(*t.tech, true)->plow_rules()->width(tech::kSpace, t.type("metal1"))[0].dist == 25);
  CHECK(plow::test::compile(*t.tech, false)->plow_rules()->width(tech::kSpace, t.type("metal1"))[0].dist == 3);
}

TEST_CASE("plow rules and the lines of other DRC styles by mode", RULES_TAGS) {
  // Q-LEGACY-154: Magic's plow client reads every line of the section.
  const Loaded t = plow_tech({}, "    style first\n    width metal1 3 \"w\"\n    style second\n    width metal1 5 \"w\"\n");
  REQUIRE(t.ok());
  const auto on = plow::test::compile(*t.tech, true);
  const auto off = plow::test::compile(*t.tech, false);
  CHECK(on->style_name() == "first");
  CHECK(on->plow_rules()->width(tech::kSpace, t.type("metal1")).size() == 1);  // 3 covered by 5
  CHECK(on->plow_rules()->width(tech::kSpace, t.type("metal1"))[0].dist == 5);
  REQUIRE(off->plow_rules()->width(tech::kSpace, t.type("metal1")).size() == 1);
  CHECK(off->plow_rules()->width(tech::kSpace, t.type("metal1"))[0].dist == 3);
}
