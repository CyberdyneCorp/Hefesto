// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// "Seal ring recipe registry" (design D4, D11): the built-in recipes chosen
// by technology name, unknown recipes, and the program-profile seam.
// Owner: RECIPE.

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "hefesto/editor/editor_state.hpp"
#include "hefesto/tapeout/sealring/recipe/recipe.hpp"
#include "sealring_fixture.hpp"

namespace sr = hefesto::tapeout::sealring;

TEST_CASE("built-in recipes by technology name", "[cap:tapeout-seal-ring][req:Seal ring recipe registry]") {
  for (const std::string name : {"sky130A", "sky130B"}) {
    const auto recipes = sr::recipes_for_name(name);
    REQUIRE(recipes.size() == 1);
    CHECK(recipes[0].name == name);
    CHECK(recipes[0].kind == sr::Kind::sky130_quadrant);
    CHECK(sr::kind_name(recipes[0].kind) == "sky130-quadrant");
    CHECK(recipes[0].ring_per_side_nm == 6000);  // 6 µm outside the chip area
    CHECK(recipes[0].grid_nm == 5);
    CHECK(recipes[0].top_cell == "advSeal_6um_gen");
  }
  const auto ihp = sr::recipes_for_name("ihp-sg13g2");
  REQUIRE(ihp.size() == 1);
  CHECK(ihp[0].kind == sr::Kind::ihp_side_corner);
  CHECK(sr::kind_name(ihp[0].kind) == "ihp-side-corner");
  CHECK(ihp[0].top_cell == "sealring");  // the PCell ring (task 6.4); -magic gives sealring_complete
  CHECK(ihp[0].grid_nm == 5);
  for (const std::string name : {"gf180mcuA", "gf180mcuB", "gf180mcuC", "gf180mcuD"}) {
    const auto gf = sr::recipes_for_name(name);
    REQUIRE(gf.size() == 1);
    CHECK(gf[0].kind == sr::Kind::native_gf180);
    CHECK(sr::kind_name(gf[0].kind) == "native");
    CHECK(gf[0].ring_per_side_nm == 26000);  // wafer.space
    CHECK(gf[0].marker_layer == "GUARD_RING_MK");
    CHECK(gf[0].grid_nm == 5);
  }
  CHECK(sr::recipes_for_name("minimum").empty());
  CHECK(sr::recipes_for_name("sky130").empty());
  CHECK(sr::recipes_for_name("gf180mcuE").empty());
}

TEST_CASE("an unknown recipe is TAPEOUT-SEALRING-002", "[cap:tapeout-seal-ring][req:Seal ring recipe registry]") {
  const auto found = sr::find_recipe(sr::recipes_for_name("sky130A"), "sky130B", "sky130A");
  REQUIRE_FALSE(found.ok());
  CHECK(found.error().code == "TAPEOUT-SEALRING-002");
  CHECK(found.error().text == "unknown seal ring recipe \"sky130B\" for technology \"sky130A\"; recipes: sky130A");
  const auto none = sr::find_recipe({}, "sky130A", "minimum");
  REQUIRE_FALSE(none.ok());
  CHECK(none.error().text.ends_with("recipes: (none)"));
  CHECK(sr::find_recipe(sr::recipes_for_name("sky130A"), "sky130A", "sky130A").ok());
}

TEST_CASE("Seal ring disabled for Tiny Tapeout", "[cap:tapeout-seal-ring][req:Seal ring recipe registry]") {
  // The shuttle's program profile is not on main yet (design D11): the test
  // builds the policy a Tiny Tapeout profile gives.
  sr::ProgramSealPolicy tiny_tapeout;
  tiny_tapeout.supplied_by_program = true;
  tiny_tapeout.program = "Tiny Tapeout";
  const auto refused = sr::check_program_policy(tiny_tapeout);
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == "TAPEOUT-SEALRING-030");
  CHECK(refused.error().text == "the Tiny Tapeout program supplies its own seal ring; none is generated");
  // No profile: the default policy supplies nothing, and generation proceeds.
  const hefesto::editor::EditorState editor;
  const sr::ProgramSealPolicy policy = sr::program_seal_policy(editor);
  CHECK_FALSE(policy.supplied_by_program);
  CHECK(sr::check_program_policy(policy).ok());
}
