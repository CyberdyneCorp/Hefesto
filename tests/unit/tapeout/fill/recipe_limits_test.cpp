// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The run-time caps of "Fill and density input limits" (Q-TAPEOUT-46;
// tasks.md 3.1): tile and window counts, shapes, no-fill entries and
// property values. Pure checks, the same in both magic-compat modes.
//
// Owner: RECIPE.

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <string>

#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/recipe/limits.hpp"

namespace fill = hefesto::tapeout::fill;

namespace {

constexpr const char* kLimits = "[cap:tapeout-fill-and-density][req:Fill and density input limits]";
constexpr fill::Nm kUm = 1'000;
constexpr fill::Nm kMm = 1'000'000;

}  // namespace

TEST_CASE("the default limits are the values of Q-TAPEOUT-46", kLimits) {
  const fill::Limits limits;
  CHECK(limits.max_file_bytes == 1'048'576);
  CHECK(limits.min_size == 1 * kUm);
  CHECK(limits.max_size == 100 * kMm);
  CHECK(limits.max_fill_tiles == 65'536);
  CHECK(limits.max_windows_per_rule == 4'194'304);
  CHECK(limits.max_nofill_entries == 65'536);
  CHECK(limits.max_property_bytes == 1'048'576);
  CHECK(limits.tile_spill_bytes == 512ULL * 1024 * 1024);
  CHECK(fill::default_max_shapes(false) == 50'000'000);
  CHECK(fill::default_max_shapes(true) == 10'000'000);
  CHECK(fill::kMaxShapesSetting == "tapeout.fill.max-shapes");
}

TEST_CASE("tile counts follow the reference's ceiling", kLimits) {
  // Spec "Tile count and names": 2920 x 3520 um in 700 um tiles is 5 x 6.
  CHECK(fill::tile_count(2920 * kUm, 3520 * kUm, 700 * kUm) == 30);
  CHECK(fill::tile_count(700 * kUm, 700 * kUm, 700 * kUm) == 1);
  CHECK(fill::tile_count(0, 700 * kUm, 700 * kUm) == 0);
  CHECK(fill::check_fill_tiles(2920 * kUm, 3520 * kUm, 700 * kUm, fill::Limits{}).ok());
}

TEST_CASE("too many sky130 tiles stop fill with TAPEOUT-FILLGEN-003", kLimits) {
  // 100 mm x 100 mm in 100 um tiles: 1,000,000 tiles > 65,536.
  const auto status = fill::check_fill_tiles(100 * kMm, 100 * kMm, 100 * kUm, fill::Limits{});
  REQUIRE_FALSE(status.ok());
  CHECK(status.error().code == fill::codes::kFillLimit);
  CHECK(status.error().text.find("1000000") != std::string::npos);
  CHECK(status.error().text.find("65536") != std::string::npos);
}

TEST_CASE("IHP edge window: windows count the backup column", kLimits) {
  // Spec "IHP edge window": 1000 um wide, 800/400 windows: x = 0 plus a
  // backup column ending at 1000.
  CHECK(fill::window_count(1000 * kUm, 800 * kUm, 800 * kUm, 400 * kUm) == 2);
  CHECK(fill::window_count(1200 * kUm, 1200 * kUm, 800 * kUm, 400 * kUm) == 4);
  CHECK(fill::window_count(500 * kUm, 500 * kUm, 800 * kUm, 400 * kUm) == 1);
}

TEST_CASE("Too many windows", kLimits) {
  // Spec scenario: a 1 um window and step on a 10 mm x 10 mm die stops that
  // rule with TAPEOUT-DENSITY-007 before any window is measured.
  const auto status = fill::check_rule_windows("tiny", 10 * kMm, 10 * kMm, 1 * kUm, 1 * kUm, fill::Limits{});
  REQUIRE_FALSE(status.ok());
  CHECK(status.error().code == fill::codes::kDensityLimit);
  CHECK(status.error().text.find("tiny") != std::string::npos);
  CHECK(fill::check_rule_windows("ok", 10 * kMm, 10 * kMm, 800 * kUm, 400 * kUm, fill::Limits{}).ok());
}

TEST_CASE("window counts saturate instead of overflowing", kLimits) {
  const fill::Nm huge = fill::Nm{1} << 40U;
  CHECK(fill::window_count(huge, huge, 1, 1) == UINT64_MAX);
  CHECK_FALSE(fill::check_rule_windows("x", huge, huge, 1, 1, fill::Limits{}).ok());
}

TEST_CASE("shape, no-fill and property caps", kLimits) {
  fill::Limits limits;
  CHECK(fill::check_fill_shapes(limits.max_shapes, limits).ok());
  CHECK(fill::check_fill_shapes(limits.max_shapes + 1, limits).error().code == fill::codes::kFillLimit);
  CHECK(fill::check_nofill_entries(65'536, limits).ok());
  CHECK(fill::check_nofill_entries(65'537, limits).error().code == fill::codes::kFillLimit);
  CHECK(fill::check_property_value("HEFESTO_NOFILL", 1'048'576, limits).ok());
  const auto big = fill::check_property_value("HEFESTO_FILL_DIGEST", 1'048'577, limits);
  REQUIRE_FALSE(big.ok());
  CHECK(big.error().text.find("HEFESTO_FILL_DIGEST") != std::string::npos);
}
