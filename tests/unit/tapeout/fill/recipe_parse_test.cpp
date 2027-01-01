// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The recipe and rule-set data file reader (tasks.md 3.1): schema 1,
// unknown fields, JSON paths, types and ranges, and the file-level input
// limits of Q-TAPEOUT-46 (the same in both magic-compat modes: the reader
// takes no compat setting).
//
// Owner: RECIPE.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <string_view>
#include <vector>

#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/recipe/catalog.hpp"

namespace fill = hefesto::tapeout::fill;

namespace {

constexpr const char* kData = "[cap:tapeout-fill-and-density][req:Fill recipe and rule-set data]";
constexpr const char* kLimits = "[cap:tapeout-fill-and-density][req:Fill and density input limits]";

// A minimal valid native recipe with `extra` spliced into the recipe object
// and `layer_extra` into its one layer.
std::string native_file(std::string_view extra = "", std::string_view layer_extra = "") {
  return std::string{R"({"schema": 1, "family": "test", "recipes": [{"id": "r", "pdks": ["p"], "kind": "native",
    "window_um": 100, "step_um": 50, )"} +
         std::string{extra} + R"("layers": [{"name": "M1", "gds": [8, 22], "drawn": [8, 0], "target": 0.3, )" +
         std::string{layer_extra} +
         R"("lattice": {"cell_um": 2, "pitch_um": 3.2, "drawn_spacing_um": 1,
           "source": {"file": "f", "ref": "r"}}}]}]})";
}

std::string tiled_file(std::string_view tile, std::string_view halo) {
  return std::string{R"({"schema": 1, "family": "test", "recipes": [{"id": "t", "pdks": ["p"],
    "kind": "magic-tiled-style", "style": "wafflefill", "tile_um": )"} +
         std::string{tile} + ", \"halo_um\": " + std::string{halo} +
         R"(, "layers": [{"name": "met1fill", "gds": [68, 99]}]}]})";
}

std::string rule_file(std::string_view rule_fields) {
  return std::string{R"({"schema": 1, "family": "test", "rule_sets": [{"id": "s", "pdks": ["p"],
    "kind": "native", "rules": [{"id": "M1.j", "layer": "8/0", )"} +
         std::string{rule_fields} + R"(, "source": {"file": "f", "ref": "r"}}]}]})";
}

fill::Limits limits() {
  return fill::Limits{};
}

void check_rejected(const std::string& text, std::string_view code, std::string_view needle) {
  const auto file = fill::parse_catalog_json(text, "project.json", limits());
  REQUIRE_FALSE(file.ok());
  CHECK(file.error().code == code);
  INFO(file.error().text);
  CHECK(file.error().text.find("project.json") != std::string::npos);
  CHECK(file.error().text.find(needle) != std::string::npos);
}

}  // namespace

TEST_CASE("a valid native recipe file is read with its sizes in nanometres", kData) {
  const auto file = fill::parse_catalog_json(native_file(), "project.json", limits());
  REQUIRE(file.ok());
  REQUIRE(file.value().recipes.size() == 1);
  const fill::Recipe& r = file.value().recipes.front();
  CHECK(r.id == "r");
  CHECK(r.kind == fill::RecipeKind::native);
  CHECK(r.window == 100'000);
  CHECK(r.step == 50'000);
  CHECK(r.origin == "project.json");
  REQUIRE(r.layers.front().lattice.has_value());
  CHECK(r.layers.front().lattice->pitch == 3'200);
  CHECK(r.layers.front().gds == fill::GdsPair{8, 22});
}

TEST_CASE("the keepouts and the base layer of a native fill layer", kData) {
  const auto file = fill::parse_catalog_json(
      native_file(R"("blockages": ["8/23", "160/0"], )",
                  R"("keepouts": [{"gds": [26, 0], "spacing_um": 1, "rule": "M1Fil.d"},
                     {"gds": [31, 0], "spacing_um": 1.1, "mode": "edge", "rule": "GFil.e"}], )"),
      "project.json", limits());
  INFO((file.ok() ? std::string{} : file.error().text));
  REQUIRE(file.ok());
  const auto& keepouts = file.value().recipes.front().layers.front().keepouts;
  REQUIRE(keepouts.size() == 2);
  CHECK(keepouts[0] == fill::Keepout{{26, 0}, 1'000, fill::KeepoutMode::area, "M1Fil.d"});
  CHECK(keepouts[1] == fill::Keepout{{31, 0}, 1'100, fill::KeepoutMode::edge, "GFil.e"});

  constexpr auto kBad = fill::codes::kInvalidRecipeFile;
  check_rejected(native_file("", R"("keepouts": [{"gds": [26, 0], "mode": "near", "rule": "r"}], )"), kBad,
                 "/recipes/0/layers/0/keepouts/0/mode");
  check_rejected(native_file("", R"("keepouts": [{"gds": [26, 0]}], )"), kBad,
                 "/recipes/0/layers/0/keepouts/0/rule");
  check_rejected(native_file("", R"("on": "M0", )"), kBad, "/recipes/0/layers/0/on");
  check_rejected(native_file("", R"("on": "M1", )"), kBad, "/recipes/0/layers/0/on");  // itself is not earlier
  for (const char* term : {"fillblock", "8", "8/", "/23", "8/23x", "8/-1", "99999/0"}) {
    check_rejected(native_file(R"("blockages": ["8/23", ")" + std::string{term} + R"("], )"), kBad,
                   "/recipes/0/blockages/1");
  }
}

TEST_CASE("more than 64 keepouts in a fill layer stop the load with TAPEOUT-FILLGEN-003", kLimits) {
  std::string rows;
  for (int i = 0; i < 65; ++i) {
    rows += std::string{i == 0 ? "" : ", "} + R"({"gds": [26, 0], "rule": "r"})";
  }
  check_rejected(native_file("", R"("keepouts": [)" + rows + "], "), fill::codes::kFillLimit,
                 "/recipes/0/layers/0/keepouts");
}

TEST_CASE("Unknown field rejected", kData) {
  // Spec scenario: a project recipe with `tile_sise` names the file and the path.
  check_rejected(native_file(R"("tile_sise": 700, )"), fill::codes::kInvalidRecipeFile, "/recipes/0/tile_sise");
  check_rejected(native_file("", R"("colour": "red", )"), fill::codes::kInvalidRecipeFile,
                 "/recipes/0/layers/0/colour");
  check_rejected(R"({"schema": 1, "family": "x", "extra": 1})", fill::codes::kInvalidRecipeFile, "/extra");
}

TEST_CASE("an unknown field in a rule set rejects the file as a rule-set file", kData) {
  check_rejected(rule_file(R"("scope": "global", "min": 0.3, "mni": 0.1)"), fill::codes::kInvalidRuleFile,
                 "/rule_sets/0/rules/0/mni");
}

TEST_CASE("a wrong schema, a missing field and a wrong type reject the file", kData) {
  check_rejected(R"({"schema": 2, "family": "x"})", fill::codes::kInvalidRecipeFile, "/schema");
  check_rejected(R"({"family": "x"})", fill::codes::kInvalidRecipeFile, "/schema");
  check_rejected(R"({"schema": 1})", fill::codes::kInvalidRecipeFile, "/family");
  check_rejected(native_file(R"("default": "yes", )"), fill::codes::kInvalidRecipeFile, "/recipes/0/default");
  check_rejected(native_file("", R"("gds": [8], )"), fill::codes::kInvalidRecipeFile, "/recipes/0/layers/0/gds");
  check_rejected("{not json", fill::codes::kInvalidRecipeFile, "not valid JSON");
  check_rejected(rule_file(R"("scope": "window", "min": 0.3)"), fill::codes::kInvalidRuleFile,
                 "/rule_sets/0/rules/0/window_um");
  check_rejected(rule_file(R"("scope": "global", "min": 1.5)"), fill::codes::kInvalidRuleFile,
                 "/rule_sets/0/rules/0/min");
  check_rejected(rule_file(R"("scope": "global", "min": 0.6, "max": 0.3)"), fill::codes::kInvalidRuleFile,
                 "min is greater than max");
}

TEST_CASE("a rule without a source trace is rejected", kData) {
  const std::string text = R"({"schema": 1, "family": "t", "rule_sets": [{"id": "s", "pdks": ["p"],
    "kind": "native", "rules": [{"id": "a", "layer": "8/0", "scope": "global", "max": 0.6}]}]})";
  check_rejected(text, fill::codes::kInvalidRuleFile, "/rule_sets/0/rules/0/source");
}

TEST_CASE("duplicate ids in one file reject it", kData) {
  const std::string text = R"({"schema": 1, "family": "t", "rule_sets": [
    {"id": "s", "pdks": ["p"], "kind": "native", "rules": []},
    {"id": "s", "pdks": ["p"], "kind": "native", "rules": []}]})";
  check_rejected(text, fill::codes::kInvalidRuleFile, "/rule_sets/1/id");
}

TEST_CASE("a rule without bounds is informational and not blocking", kData) {
  const auto file = fill::parse_catalog_json(rule_file(R"("scope": "global")"), "f.json", limits());
  REQUIRE(file.ok());
  const fill::DensityRule& rule = file.value().rule_sets.front().rules.front();
  CHECK_FALSE(rule.blocking);
  CHECK_FALSE(rule.min.has_value());
  CHECK_FALSE(rule.max.has_value());
}

TEST_CASE("a rule's exclusive flag is optional and needs a bound", kData) {
  const auto plain = fill::parse_catalog_json(rule_file(R"("scope": "global", "max": 0.3)"), "f.json", limits());
  REQUIRE(plain.ok());
  CHECK_FALSE(plain.value().rule_sets.front().rules.front().exclusive);
  const auto set = fill::parse_catalog_json(rule_file(R"("scope": "global", "max": 0.3, "exclusive": true)"), "f.json",
                                            limits());
  REQUIRE(set.ok());
  CHECK(set.value().rule_sets.front().rules.front().exclusive);
  check_rejected(rule_file(R"("scope": "global", "exclusive": true)"), fill::codes::kInvalidRuleFile,
                 "exclusive needs min or max");
  check_rejected(rule_file(R"("scope": "global", "max": 0.3, "exclusive": 1)"), fill::codes::kInvalidRuleFile,
                 "exclusive");
}

TEST_CASE("Tiny tile rejected", kLimits) {
  // Spec scenario: a 0.5 µm tile is a value out of range in the file.
  check_rejected(tiled_file("0.5", "0"), fill::codes::kInvalidRecipeFile, "/recipes/0/tile_um");
}

TEST_CASE("sizes are 1 um to 100 mm and whole nanometres", kLimits) {
  CHECK(fill::parse_catalog_json(tiled_file("1", "0"), "f", limits()).ok());
  CHECK(fill::parse_catalog_json(tiled_file("100000", "0"), "f", limits()).ok());
  check_rejected(tiled_file("100000.001", "0"), fill::codes::kInvalidRecipeFile, "/recipes/0/tile_um");
  check_rejected(tiled_file("1e300", "0"), fill::codes::kInvalidRecipeFile, "/recipes/0/tile_um");
  check_rejected(tiled_file("-700", "0"), fill::codes::kInvalidRecipeFile, "/recipes/0/tile_um");
  check_rejected(tiled_file("700.0001", "0"), fill::codes::kInvalidRecipeFile, "whole number of nanometres");
  check_rejected(native_file(R"("halo_um": 1, )"), fill::codes::kInvalidRecipeFile, "/recipes/0/halo_um");
}

TEST_CASE("the halo is at most half the tile", kLimits) {
  CHECK(fill::parse_catalog_json(tiled_file("700", "350"), "f", limits()).ok());
  check_rejected(tiled_file("700", "350.001"), fill::codes::kInvalidRecipeFile, "/recipes/0/halo_um");
}

TEST_CASE("a data file over 1 MiB stops the load with TAPEOUT-FILLGEN-003", kLimits) {
  std::string text = native_file();
  text.append(fill::Limits{}.max_file_bytes, ' ');
  const auto file = fill::parse_catalog_json(text, "big.json", limits());
  REQUIRE_FALSE(file.ok());
  CHECK(file.error().code == fill::codes::kFillLimit);
  CHECK(file.error().text.find("1048576") != std::string::npos);
}

TEST_CASE("a data file nested deeper than 64 levels stops the load", kLimits) {
  const std::string text = std::string(65, '[') + std::string(65, ']');
  const auto file = fill::parse_catalog_json(text, "deep.json", limits());
  REQUIRE_FALSE(file.ok());
  CHECK(file.error().code == fill::codes::kFillLimit);
  // Brackets inside strings do not count.
  const std::string quoted = R"({"schema": 1, "family": ")" + std::string(100, '[') + R"("})";
  CHECK(fill::parse_catalog_json(quoted, "q.json", limits()).ok());
}

TEST_CASE("more than 256 recipes stop the load with TAPEOUT-FILLGEN-003", kLimits) {
  fill::Limits small;
  small.max_recipes = 1;
  const std::string two = R"({"schema": 1, "family": "t", "recipes": [{}, {}]})";
  const auto file = fill::parse_catalog_json(two, "f", small);
  REQUIRE_FALSE(file.ok());
  CHECK(file.error().code == fill::codes::kFillLimit);
  CHECK(fill::Limits{}.max_recipes == 256);
}

TEST_CASE("more than 1,024 rules stop the load with TAPEOUT-DENSITY-007", kLimits) {
  fill::Limits small;
  small.max_rules = 2;
  const std::string three = R"({"schema": 1, "family": "t", "rule_sets": [
    {"id": "a", "pdks": ["p"], "kind": "native", "rules": [{}, {}]},
    {"id": "b", "pdks": ["p"], "kind": "native", "rules": [{}]}]})";
  const auto file = fill::parse_catalog_json(three, "f", small);
  REQUIRE_FALSE(file.ok());
  CHECK(file.error().code == fill::codes::kDensityLimit);
  CHECK(fill::Limits{}.max_rules == 1024);
}

TEST_CASE("more than 64 fill layers in a recipe stop the load with TAPEOUT-FILLGEN-003", kLimits) {
  fill::Limits small;
  small.max_layers = 0;
  const auto file = fill::parse_catalog_json(native_file(), "f", small);
  REQUIRE_FALSE(file.ok());
  CHECK(file.error().code == fill::codes::kFillLimit);
  CHECK(fill::Limits{}.max_layers == 64);
}

TEST_CASE("recipe options: clamp, gds_layers and on-request layers", kData) {
  const std::string text = R"({"schema": 1, "family": "t", "recipes": [{"id": "m", "pdks": ["p"],
    "kind": "magic-paint-style", "style": "metfill",
    "options": {"clamp": "extent", "gds_layers": "x28", "layers": ["difffill"], "keep_tiles": true},
    "x28_map": [{"from": [65, 99], "to": [23, 28]}],
    "layers": [{"name": "difffill", "paint_type": "filldiff", "gds": [22, 4], "on_request": true}]}]})";
  const auto file = fill::parse_catalog_json(text, "f", limits());
  REQUIRE(file.ok());
  const fill::RecipeOptions& o = file.value().recipes.front().options;
  CHECK(o.clamp == fill::Clamp::extent);
  CHECK(o.gds_layers == fill::GdsLayers::x28);
  CHECK(o.keep_tiles);
  CHECK(o.layers == std::vector<std::string>{"difffill"});
  std::string bad = text;
  bad.replace(bad.find("\"x28_map\""), std::string_view{R"("x28_map": [{"from": [65, 99], "to": [23, 28]}],)"}.size(),
              "");
  check_rejected(bad, fill::codes::kInvalidRecipeFile, "needs an x28_map");
}

namespace {

// rule_file() with its layer expression replaced by `layer`.
std::string rule_with_layer(std::string_view layer) {
  std::string text = rule_file(R"("scope": "global", "max": 0.6)");
  const std::string_view old{R"("layer": "8/0")"};
  text.replace(text.find(old), old.size(), std::string{R"("layer": ")"} + std::string{layer} + "\"");
  return text;
}

}  // namespace

TEST_CASE("a rule's layer expression is checked when the file is read", kData) {
  // Regression: the expression was stored unparsed, so a malformed one only
  // failed when a run used it.
  for (const char* good : {"m1_all", "8/0", "8/0 + 8/22 - 8/24", "67/0-4,6-9,11-43,45-* + 56/28", "65535/65535"}) {
    INFO(good);
    CHECK(fill::parse_catalog_json(rule_with_layer(good), "f", limits()).ok());
  }
  for (const char* bad : {"", "8/", "8/0 +", "8/0 ++ 8/1", "8/4-2", "65536/0", "8/0 * 9/0", "/0", "8/0,", "x y"}) {
    INFO(bad);
    check_rejected(rule_with_layer(bad), fill::codes::kInvalidRuleFile, "/rule_sets/0/rules/0/layer");
  }
}

TEST_CASE("a window step larger than the window rejects the file", kData) {
  // Regression: step > window left gaps between windows and was accepted.
  CHECK(fill::parse_catalog_json(rule_file(R"("scope": "window", "window_um": 800, "step_um": 800)"), "f", limits())
            .ok());
  check_rejected(rule_file(R"("scope": "window", "window_um": 400, "step_um": 800)"), fill::codes::kInvalidRuleFile,
                 "/rule_sets/0/rules/0/step_um");
  std::string recipe = native_file();
  const std::string_view step{R"("step_um": 50)"};
  recipe.replace(recipe.find(step), step.size(), R"("step_um": 150)");
  check_rejected(recipe, fill::codes::kInvalidRecipeFile, "/recipes/0/step_um");
}

TEST_CASE("an x28_map that remaps one GDS pair twice rejects the file", kData) {
  // Regression: duplicate remap sources were accepted, the first silently winning.
  const std::string text = R"({"schema": 1, "family": "t", "recipes": [{"id": "m", "pdks": ["p"],
    "kind": "magic-paint-style", "style": "metfill",
    "x28_map": [{"from": [65, 99], "to": [23, 28]}, {"from": [65, 99], "to": [24, 28]}],
    "layers": [{"name": "difffill", "gds": [22, 4]}]}]})";
  check_rejected(text, fill::codes::kInvalidRecipeFile, "/recipes/0/x28_map/1/from");
}

namespace {

// A magic-paint-style recipe whose x28_map has `rows` distinct rows.
std::string remap_file(int rows) {
  std::string map;
  for (int i = 0; i < rows; ++i) {
    map += std::string{i == 0 ? "" : ", "} + "{\"from\": [" + std::to_string(i) + ", 99], \"to\": [" +
           std::to_string(i) + ", 28]}";
  }
  return R"({"schema": 1, "family": "t", "recipes": [{"id": "m", "pdks": ["p"],
    "kind": "magic-paint-style", "style": "metfill", "x28_map": [)" +
         map + R"(], "layers": [{"name": "difffill", "gds": [22, 4]}]}]})";
}

}  // namespace

TEST_CASE("an x28_map longer than the fill-layer limit stops the load with TAPEOUT-FILLGEN-003", kLimits) {
  // Regression: the table had no count cap and each row was compared with
  // every earlier one, so a crafted 1 MiB file cost ~10^9 comparisons.
  const auto ok = fill::parse_catalog_json(remap_file(64), "f", limits());
  REQUIRE(ok.ok());
  CHECK(ok.value().recipes.front().x28_map.size() == 64);
  const auto over = fill::parse_catalog_json(remap_file(65), "f", limits());
  REQUIRE_FALSE(over.ok());
  CHECK(over.error().code == fill::codes::kFillLimit);
  CHECK(over.error().text.find("/recipes/0/x28_map") != std::string::npos);
}
