// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The bundled data files assets/tapeout/fill/{sky130,gf180mcu,ihp}.json
// (tasks.md 3.2): each parses, every rule and every fill layer carries a
// source trace, and the values the spec tables state are the ones shipped.
//
// Owner: RECIPE.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/tapeout/fill/recipe/catalog.hpp"

namespace fill = hefesto::tapeout::fill;

namespace {

constexpr const char* kData = "[cap:tapeout-fill-and-density][req:Fill recipe and rule-set data]";
constexpr const char* kRules = "[cap:tapeout-fill-and-density][req:Density rule sets]";

fill::CatalogFile bundled(std::string_view family) {
  const auto text = fill::bundled_file(family);
  REQUIRE(text.has_value());
  auto file = fill::parse_catalog_json(*text, family, fill::Limits{});
  INFO((file.ok() ? std::string{} : file.error().text));
  REQUIRE(file.ok());
  return std::move(file).value();
}

bool traced(const fill::SourceTrace& trace) {
  return !trace.file.empty() && !trace.ref.empty() && !trace.rule.empty();
}

const fill::DensityRule* rule(const fill::CatalogFile& file, std::string_view set, std::string_view id) {
  for (const auto& rs : file.rule_sets) {
    if (rs.id != set) {
      continue;
    }
    const auto it = std::find_if(rs.rules.begin(), rs.rules.end(), [&](const auto& r) { return r.id == id; });
    return it == rs.rules.end() ? nullptr : &*it;
  }
  return nullptr;
}

}  // namespace

TEST_CASE("every built-in file parses and every rule and fill layer has a source trace", kData) {
  for (const char* family : {"sky130", "gf180mcu", "ihp"}) {
    INFO(family);
    const fill::CatalogFile file = bundled(family);
    CHECK(file.family == family);
    CHECK_FALSE(file.recipes.empty());
    CHECK_FALSE(file.rule_sets.empty());
    for (const auto& recipe : file.recipes) {
      INFO(recipe.id);
      CHECK(traced(recipe.source));
      for (const auto& layer : recipe.layers) {
        INFO(layer.name);
        CHECK(traced(layer.source));
        CHECK((!layer.lattice || traced(layer.lattice->source)));
      }
    }
    for (const auto& rs : file.rule_sets) {
      for (const auto& r : rs.rules) {
        INFO(r.id);
        CHECK(traced(r.source));
      }
    }
  }
  CHECK_FALSE(fill::bundled_file("scmos").has_value());
}

TEST_CASE("every built-in recipe names its rule set", kData) {
  for (const char* family : {"sky130", "gf180mcu", "ihp"}) {
    const fill::CatalogFile file = bundled(family);
    for (const auto& recipe : file.recipes) {
      INFO(recipe.id);
      const bool found = std::any_of(file.rule_sets.begin(), file.rule_sets.end(),
                                     [&](const auto& rs) { return rs.id == recipe.rule_set; });
      CHECK(found);
    }
  }
}

TEST_CASE("sky130 check_density limits and POLY informational", kRules) {
  const fill::CatalogFile file = bundled("sky130");
  struct Bound {
    const char* id;
    double min;
    double max;
  };
  for (const Bound b : {Bound{"FOM", 0.33, 0.57}, Bound{"LI1", 0.35, 0.60}, Bound{"MET1", 0.35, 0.60},
                        Bound{"MET4", 0.35, 0.60}, Bound{"MET5", 0.45, 0.76}}) {
    INFO(b.id);
    const fill::DensityRule* r = rule(file, "sky130-checkdensity", b.id);
    REQUIRE(r != nullptr);
    CHECK(r->min == b.min);
    CHECK(r->max == b.max);
    CHECK(r->window == 700'000);
    CHECK(r->step == 70'000);
    CHECK(r->blocking);
  }
  for (const char* id : {"POLY", "POLY.global"}) {
    const fill::DensityRule* poly = rule(file, "sky130-checkdensity", id);
    REQUIRE(poly != nullptr);
    CHECK_FALSE(poly->min.has_value());
    CHECK_FALSE(poly->max.has_value());
    CHECK_FALSE(poly->blocking);
  }
}

TEST_CASE("sky130 precheck pd.1d rules over 235/4", kRules) {
  const fill::CatalogFile file = bundled("sky130");
  for (const char* id : {"li1.pd.1d", "m1.pd.1d", "m2.pd.1d", "m3.pd.1d", "m4.pd.1d"}) {
    const fill::DensityRule* r = rule(file, "sky130-precheck", id);
    REQUIRE(r != nullptr);
    CHECK(r->scope == fill::RuleScope::global);
    CHECK(r->max == 0.60);
  }
  const fill::DensityRule* m5 = rule(file, "sky130-precheck", "m5.pd.1d");
  REQUIRE(m5 != nullptr);
  CHECK(m5->max == 0.76);
  const auto set = std::find_if(file.rule_sets.begin(), file.rule_sets.end(),
                                [](const auto& rs) { return rs.id == "sky130-precheck"; });
  REQUIRE(set != file.rule_sets.end());
  REQUIRE_FALSE(set->boundary.empty());
  CHECK(set->boundary.front().gds == fill::GdsPair{235, 4});
}

TEST_CASE("the Caravel gf180mcu COMP rule", kRules) {
  const fill::CatalogFile file = bundled("gf180mcu");
  const fill::DensityRule* comp = rule(file, "gf180mcu-precheck", "comp.density");
  REQUIRE(comp != nullptr);
  CHECK(comp->scope == fill::RuleScope::global);
  CHECK(comp->max == 0.70);
}

TEST_CASE("the gf180mcu boundary is PR_bndry 0/0, then 235/4", "[cap:tapeout-fill-and-density][req:Density boundary selection]") {
  // Q-TAPEOUT-122: the PDK's own boundary first, the Caravel precheck's second.
  const fill::CatalogFile file = bundled("gf180mcu");
  const auto set = std::find_if(file.rule_sets.begin(), file.rule_sets.end(),
                                [](const auto& rs) { return rs.id == "gf180mcu-precheck"; });
  REQUIRE(set != file.rule_sets.end());
  REQUIRE(set->boundary.size() == 2);
  CHECK(set->boundary[0].name == "PR_bndry");
  CHECK(set->boundary[0].gds == fill::GdsPair{0, 0});
  CHECK(set->boundary[1].gds == fill::GdsPair{235, 4});
}

TEST_CASE("gf180mcu-native uses a 100 um window and step, retargeted from the deck", "[cap:tapeout-fill-and-density][req:Native fill for KLayout-only PDKs]") {
  // Q-TAPEOUT-123 window; task 4.5 retargeted it from the deck's global
  // minimums (Q-TAPEOUT-77), so it is no longer provisional.
  const fill::CatalogFile file = bundled("gf180mcu");
  const auto recipe = std::find_if(file.recipes.begin(), file.recipes.end(),
                                   [](const auto& r) { return r.id == "gf180mcu-native"; });
  REQUIRE(recipe != file.recipes.end());
  CHECK(recipe->window == 100'000);
  CHECK(recipe->step == 100'000);
  CHECK_FALSE(recipe->provisional);
  // The design manual's dummy squares and the deck's spacings (tasks.md 8.1).
  const fill::FillLayer& comp = recipe->layers.at(0);
  CHECK(comp.paint_type == "filldiff");
  CHECK(comp.lattice->cell == 5'000);           // DCF.1c
  CHECK(comp.lattice->pitch == 8'000);          // DCF.2a
  CHECK(comp.lattice->drawn_spacing == 3'500);  // DCF.4
  const fill::FillLayer& poly = recipe->layers.at(1);
  CHECK(poly.on == "COMP");                     // DPF.1
  CHECK(poly.lattice->cell == 5'600);
  CHECK(poly.lattice->pitch == comp.lattice->pitch);
  CHECK(poly.lattice->drawn_spacing == 5'000);  // DPF.5
  for (std::size_t i = 2; i < recipe->layers.size(); ++i) {
    const fill::FillLayer& metal = recipe->layers[i];
    INFO(metal.name);
    CHECK(metal.lattice->cell == 2'000);           // DM.1
    CHECK(metal.lattice->pitch == 3'200);          // DM.2a
    CHECK(metal.lattice->drawn_spacing == 2'000);  // DM.3
    CHECK(metal.keepouts.size() == 6);             // DM.8
  }
}

TEST_CASE("the IHP density rules", kRules) {
  const fill::CatalogFile file = bundled("ihp");
  struct Expect {
    const char* id;
    fill::RuleScope scope;
    std::optional<double> min;
    std::optional<double> max;
  };
  const Expect expected[] = {
      {"AFil.g", fill::RuleScope::global, 0.35, std::nullopt},
      {"AFil.g1", fill::RuleScope::global, std::nullopt, 0.55},
      {"AFil.g2", fill::RuleScope::window, 0.25, std::nullopt},
      {"AFil.g3", fill::RuleScope::window, std::nullopt, 0.65},
      {"GFil.g", fill::RuleScope::global, 0.15, std::nullopt},
      {"M1.j", fill::RuleScope::global, 0.35, std::nullopt},
      {"M5.k", fill::RuleScope::global, std::nullopt, 0.60},
      {"M2Fil.h", fill::RuleScope::window, 0.25, std::nullopt},
      {"M5Fil.k", fill::RuleScope::window, std::nullopt, 0.75},
      {"TM1.c", fill::RuleScope::global, 0.25, std::nullopt},
      {"TM2.d", fill::RuleScope::global, std::nullopt, 0.70},
      {"LBE.i", fill::RuleScope::global, std::nullopt, 0.20},             // Q-TAPEOUT-248
      {"Slt.i_M1", fill::RuleScope::region, std::nullopt, std::nullopt},  // per plate, not measured
      {"Slt.i_TM2", fill::RuleScope::region, std::nullopt, std::nullopt},
  };
  for (const Expect& e : expected) {
    INFO(e.id);
    const fill::DensityRule* r = rule(file, "ihp-density", e.id);
    REQUIRE(r != nullptr);
    CHECK(r->scope == e.scope);
    CHECK(r->min == e.min);
    CHECK(r->max == e.max);
    if (e.scope == fill::RuleScope::window) {
      CHECK(r->window == 800'000);
      CHECK(r->step == 400'000);
    }
  }
}

TEST_CASE("only the IHP window rules have exclusive bounds", kRules) {
  // Q-TAPEOUT-341: density.drc selects windows with the closed ranges
  // 0.0..min and max..1.0, and compares its global rules with < and >.
  std::size_t exclusive = 0;
  for (const char* family : {"sky130", "gf180mcu", "ihp"}) {
    const fill::CatalogFile file = bundled(family);
    for (const fill::RuleSet& set : file.rule_sets) {
      for (const fill::DensityRule& r : set.rules) {
        INFO(set.id << "/" << r.id);
        CHECK(r.exclusive == (set.id == "ihp-density" && r.scope == fill::RuleScope::window));
        exclusive += r.exclusive ? 1 : 0;
      }
    }
  }
  CHECK(exclusive == 12);
}

TEST_CASE("the IHP native recipe has a square lattice per layer on the filler datatype",
          "[cap:tapeout-fill-and-density][req:Native fill for KLayout-only PDKs]") {
  const fill::CatalogFile file = bundled("ihp");
  REQUIRE(file.recipes.size() == 1);
  const fill::Recipe& recipe = file.recipes.front();
  CHECK(recipe.kind == fill::RecipeKind::native);
  CHECK(recipe.pdks == std::vector<std::string>{"ihp-sg13g2", "ihp-sg13cmos5l"});
  for (const auto& layer : recipe.layers) {
    INFO(layer.name);
    CHECK(layer.gds.datatype == 22);
    REQUIRE(layer.lattice.has_value());
    CHECK(layer.lattice->pitch > layer.lattice->cell);
    CHECK(layer.target.has_value());
    CHECK_FALSE(layer.paint_type.empty());
    CHECK_FALSE(layer.keepouts.empty());
  }
}
