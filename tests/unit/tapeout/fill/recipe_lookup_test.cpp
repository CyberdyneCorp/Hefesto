// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Recipe and rule-set lookup (tasks.md 3.1; Q-TAPEOUT-45): project file,
// then the PDK pack's libs.tech/hefesto/fill.json, then the bundled file;
// the first definition of an id wins; rejected files contribute nothing.
//
// Owner: RECIPE.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <string_view>
#include <utility>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/recipe/catalog.hpp"

namespace fill = hefesto::tapeout::fill;
namespace platform = hefesto::platform;

namespace {

constexpr const char* kData = "[cap:tapeout-fill-and-density][req:Fill recipe and rule-set data]";
constexpr const char* kRegistry = "[cap:tapeout-fill-and-density][req:Fill recipe registry]";

constexpr const char* kProjectRules = R"({"schema": 1, "family": "sky130", "rule_sets": [
  {"id": "sky130-checkdensity", "pdks": ["sky130A"], "default": true, "kind": "check-density",
   "rules": [{"id": "MET1", "layer": "m1_all", "scope": "window", "window_um": 700, "step_um": 70,
              "min": 0.35, "max": 0.65, "source": {"file": "project", "ref": "local"}}]}]})";

fill::CatalogSources sources(platform::FileSystem& fs, std::string variant) {
  fill::CatalogSources s;
  s.fs = &fs;
  s.pdk_variant = std::move(variant);
  return s;
}

void write(platform::MemoryFileSystem& fs, const char* path, std::string_view text) {
  REQUIRE(fs.write_atomic(path, text).ok());
}

}  // namespace

TEST_CASE("Recipe lookup", kRegistry) {
  // Spec scenario: a project pinning sky130A gets the magic-tiled-style
  // recipe with style wafflefill(tiled) loaded from sky130A-GDS.tech.
  platform::MemoryFileSystem fs;
  const auto catalog = fill::load_catalog(sources(fs, "sky130A"), fill::Limits{});
  REQUIRE(catalog.ok());
  const fill::Recipe* recipe = fill::default_recipe(catalog.value(), "sky130A");
  REQUIRE(recipe != nullptr);
  CHECK(recipe->id == "sky130-fill");
  CHECK(recipe->kind == fill::RecipeKind::magic_tiled_style);
  CHECK(recipe->style == "wafflefill");
  CHECK(recipe->variant == "tiled");
  CHECK(recipe->tech == "<variant>-GDS.tech");
  CHECK(recipe->tile == 700'000);
  CHECK(recipe->halo == 1'600);
  CHECK(recipe->options.clamp == fill::Clamp::reference);
  CHECK(recipe->options.gds_layers == fill::GdsLayers::x99);
  CHECK(recipe->origin == "bundled:assets/tapeout/fill/sky130.json");
  CHECK(catalog.value().rejected.empty());
}

TEST_CASE("gf180mcu default recipe", kRegistry) {
  // Spec scenario: gf180mcuD with no recipe named uses gf180mcu-native, and
  // the list also has gf180mcu-metfill.
  platform::MemoryFileSystem fs;
  const auto catalog = fill::load_catalog(sources(fs, "gf180mcuD"), fill::Limits{});
  REQUIRE(catalog.ok());
  const fill::Recipe* recipe = fill::default_recipe(catalog.value(), "gf180mcuD");
  REQUIRE(recipe != nullptr);
  CHECK(recipe->id == "gf180mcu-native");
  CHECK(recipe->kind == fill::RecipeKind::native);
  // Task 4.5: no longer provisional; each layer targets its deck minimum
  // (Q-TAPEOUT-77).
  CHECK_FALSE(recipe->provisional);
  for (const fill::FillLayer& layer : recipe->layers) {
    INFO(layer.name);
    const double expected = layer.name == "COMP" ? 0.25 : layer.name == "Poly2" ? 0.14 : 0.30;
    CHECK(layer.target == expected);
  }
  const fill::Recipe* metfill = fill::find_recipe(catalog.value(), "gf180mcu-metfill");
  REQUIRE(metfill != nullptr);
  CHECK(metfill->kind == fill::RecipeKind::magic_paint_style);
  CHECK(metfill->style == "metfill");
}

TEST_CASE("gf180mcu metfill generates diff and poly fill only on request", kRegistry) {
  platform::MemoryFileSystem fs;
  const auto catalog = fill::load_catalog(sources(fs, "gf180mcuD"), fill::Limits{});
  REQUIRE(catalog.ok());
  const fill::Recipe* metfill = fill::find_recipe(catalog.value(), "gf180mcu-metfill");
  REQUIRE(metfill != nullptr);
  CHECK(metfill->options.layers.empty());
  for (const fill::FillLayer& layer : metfill->layers) {
    INFO(layer.name);
    CHECK(layer.on_request == (layer.name == "difffill" || layer.name == "polyfill"));
  }
}

TEST_CASE("the sky130 x/28 mapping puts met1 fill on 36/28", kRegistry) {
  platform::MemoryFileSystem fs;
  const auto catalog = fill::load_catalog(sources(fs, "sky130B"), fill::Limits{});
  REQUIRE(catalog.ok());
  const fill::Recipe* recipe = fill::default_recipe(catalog.value(), "sky130B");
  REQUIRE(recipe != nullptr);
  REQUIRE(recipe->x28_map.size() == 8);
  bool met1 = false;
  for (const fill::GdsRemap& row : recipe->x28_map) {
    CHECK(row.from.datatype == 99);
    CHECK(row.to.datatype == 28);
    met1 = met1 || (row.from == fill::GdsPair{68, 99} && row.to == fill::GdsPair{36, 28});
  }
  CHECK(met1);
  const fill::Recipe* extent = fill::find_recipe(catalog.value(), "sky130-fill-extent");
  REQUIRE(extent != nullptr);
  CHECK(extent->options.clamp == fill::Clamp::extent);
}

TEST_CASE("Project override", kData) {
  // Spec scenario: a project file defining sky130-checkdensity with MET1
  // max 0.65 wins, and names itself as the source.
  platform::MemoryFileSystem fs;
  write(fs, "/proj/fill.json", kProjectRules);
  auto s = sources(fs, "sky130A");
  s.project_file = "/proj/fill.json";
  const auto catalog = fill::load_catalog(s, fill::Limits{});
  REQUIRE(catalog.ok());
  const fill::RuleSet* rules = fill::default_rule_set(catalog.value(), "sky130A");
  REQUIRE(rules != nullptr);
  CHECK(rules->id == "sky130-checkdensity");
  CHECK(rules->origin == "/proj/fill.json");
  REQUIRE(rules->rules.size() == 1);
  CHECK(rules->rules.front().max == 0.65);
  // Ids the project does not define still come from the bundled file.
  const fill::RuleSet* precheck = fill::find_rule_set(catalog.value(), "sky130-precheck");
  REQUIRE(precheck != nullptr);
  CHECK(precheck->origin == "bundled:assets/tapeout/fill/sky130.json");
}

TEST_CASE("the PDK pack file comes after the project file and before the bundled file", kData) {
  platform::MemoryFileSystem fs;
  write(fs, "/pdk/sky130A/libs.tech/hefesto/fill.json",
        R"({"schema": 1, "family": "sky130", "recipes": [{"id": "sky130-fill", "pdks": ["sky130A"],
            "default": true, "kind": "magic-tiled-style", "style": "wafflefill", "tile_um": 350,
            "layers": [{"name": "met1fill", "gds": [68, 99]}]}]})");
  auto s = sources(fs, "sky130A");
  s.pdk_root = "/pdk/sky130A";
  const auto catalog = fill::load_catalog(s, fill::Limits{});
  REQUIRE(catalog.ok());
  const fill::Recipe* recipe = fill::default_recipe(catalog.value(), "sky130A");
  REQUIRE(recipe != nullptr);
  CHECK(recipe->tile == 350'000);
  CHECK(recipe->origin == "/pdk/sky130A/libs.tech/hefesto/fill.json");
  // A pack without the file is skipped silently.
  platform::MemoryFileSystem empty;
  auto none = sources(empty, "sky130A");
  none.pdk_root = "/pdk/sky130A";
  const auto bundled = fill::load_catalog(none, fill::Limits{});
  REQUIRE(bundled.ok());
  CHECK(bundled.value().rejected.empty());
}

TEST_CASE("a rejected project file contributes nothing and the bundled recipe is used", kData) {
  // Spec scenario "Unknown field rejected", through the lookup.
  platform::MemoryFileSystem fs;
  write(fs, "/proj/fill.json",
        R"({"schema": 1, "family": "sky130", "recipes": [{"id": "sky130-fill", "pdks": ["sky130A"],
            "default": true, "kind": "magic-tiled-style", "style": "wafflefill", "tile_sise": 700,
            "layers": [{"name": "met1fill", "gds": [68, 99]}]}]})");
  auto s = sources(fs, "sky130A");
  s.project_file = "/proj/fill.json";
  const auto catalog = fill::load_catalog(s, fill::Limits{});
  REQUIRE(catalog.ok());
  REQUIRE(catalog.value().rejected.size() == 1);
  const auto& rejected = catalog.value().rejected.front();
  CHECK(rejected.code == fill::codes::kInvalidRecipeFile);
  CHECK(rejected.text.find("/proj/fill.json") != std::string::npos);
  CHECK(rejected.text.find("/recipes/0/tile_sise") != std::string::npos);
  const fill::Recipe* recipe = fill::default_recipe(catalog.value(), "sky130A");
  REQUIRE(recipe != nullptr);
  CHECK(recipe->origin == "bundled:assets/tapeout/fill/sky130.json");
  CHECK(recipe->tile == 700'000);
}

TEST_CASE("a missing project file is reported and lookup goes on", kData) {
  platform::MemoryFileSystem fs;
  auto s = sources(fs, "ihp-sg13g2");
  s.project_file = "/proj/missing.json";
  const auto catalog = fill::load_catalog(s, fill::Limits{});
  REQUIRE(catalog.ok());
  CHECK(catalog.value().rejected.size() == 1);
  CHECK(fill::default_recipe(catalog.value(), "ihp-sg13g2") != nullptr);
}

TEST_CASE("an oversized project file stops the lookup with TAPEOUT-FILLGEN-003",
          "[cap:tapeout-fill-and-density][req:Fill and density input limits]") {
  platform::MemoryFileSystem fs;
  write(fs, "/proj/fill.json", std::string(fill::Limits{}.max_file_bytes + 1, ' '));
  auto s = sources(fs, "sky130A");
  s.project_file = "/proj/fill.json";
  const auto catalog = fill::load_catalog(s, fill::Limits{});
  REQUIRE_FALSE(catalog.ok());
  CHECK(catalog.error().code == fill::codes::kFillLimit);
}

TEST_CASE("a project file can hide every default recipe of a PDK", kRegistry) {
  // Regression (fuzz_fill_recipe aborted here): redefining both sky130 recipe
  // ids for another PDK is valid; sky130A then has no default recipe.
  platform::MemoryFileSystem fs;
  write(fs, "/proj/fill.json",
        R"({"schema":1,"family":"x","recipes":[
            {"id":"sky130-fill","pdks":["x"],"kind":"magic-paint-style","style":"s","layers":[{"name":"a","gds":[1,1]}]},
            {"id":"sky130-fill-extent","pdks":["x"],"kind":"magic-paint-style","style":"s","layers":[{"name":"a","gds":[1,1]}]}]})");
  auto s = sources(fs, "sky130A");
  s.project_file = "/proj/fill.json";
  const auto catalog = fill::load_catalog(s, fill::Limits{});
  REQUIRE(catalog.ok());
  CHECK(catalog.value().rejected.empty());
  CHECK(fill::find_recipe(catalog.value(), "sky130-fill") != nullptr);
  CHECK(fill::default_recipe(catalog.value(), "sky130A") == nullptr);
}

TEST_CASE("an unknown PDK has no recipe", kRegistry) {
  platform::MemoryFileSystem fs;
  const auto catalog = fill::load_catalog(sources(fs, "scmos"), fill::Limits{});
  REQUIRE_FALSE(catalog.ok());
  CHECK(catalog.error().code == fill::codes::kNoRecipe);
  CHECK(fill::family_of("sky130B") == "sky130");
  CHECK(fill::family_of("gf180mcuA") == "gf180mcu");
  CHECK(fill::family_of("ihp-sg13cmos5l") == "ihp");
  CHECK(fill::family_of("scmos").empty());
}
