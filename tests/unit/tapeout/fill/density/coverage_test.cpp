// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Window coverage for fill and density (capability tapeout-fill-and-density,
// "Window coverage measurement"; openspec/changes/m13-tapeout-fill tasks 6.1),
// including the Q-MASK-325 split-tile branch in both magic-compat modes.
//
// Owner: COVERAGE.

#include <catch2/catch_test_macros.hpp>
#include <cstdint>

#include "density_fixture.hpp"
#include "hefesto/db/plane.hpp"
#include "hefesto/tapeout/fill/density/coverage.hpp"

namespace hefesto::tapeout::fill::test {

TEST_CASE("Half-covered window", "[cap:tapeout-fill-and-density][req:Window coverage measurement]") {
  for (const bool on : {true, false}) {
    DensityFixture f(on);
    f.select_density();
    db::CellDef& top = f.cell("top");
    f.paint(top, f.metal[0], Rect{0, 0, 35, 70});
    const diag::Outcome<float> d = coverage(f.ed, top, "m1_all", Rect{0, 0, 70, 70}, on);
    REQUIRE(d.ok());
    CHECK(d.value() == 0.5F);
  }
}

TEST_CASE("Coverage counts a split tile per Q-MASK-325 in each magic-compat mode",
          "[cap:tapeout-fill-and-density][req:Window coverage measurement]") {
  DensityFixture f;
  f.select_density();
  db::CellDef& top = f.cell("top");
  f.paint(top, f.metal[0], Rect{0, 0, 70, 70}, db::TriangleSpec{db::Diagonal::ne_sw, true});

  SECTION("magic-compat ON copies Magic: the full rectangle") {
    const diag::Outcome<float> d = coverage(f.ed, top, "m1_all", Rect{0, 0, 70, 70}, true);
    REQUIRE(d.ok());
    CHECK(d.value() == 1.0F);
  }
  SECTION("magic-compat OFF counts half the rectangle") {
    const diag::Outcome<float> d = coverage(f.ed, top, "m1_all", Rect{0, 0, 70, 70}, false);
    REQUIRE(d.ok());
    CHECK(d.value() == 0.5F);
  }
}

TEST_CASE("Coverage of an odd split tile is halved exactly in 64 bits",
          "[cap:tapeout-fill-and-density][req:Window coverage measurement]") {
  DensityFixture f(false);
  f.select_density();
  db::CellDef& top = f.cell("top");
  // A 3 x 3 triangle: 9 / 2 rounds down once, at the end (twice the area summed).
  f.paint(top, f.metal[0], Rect{0, 0, 3, 3}, db::TriangleSpec{db::Diagonal::nw_se, false});
  mask::GenerationContext ctx;
  const diag::Outcome<CoverageArea> c = measure_coverage(coverage_source(f.ed, false), *f.ed.mask.output_styles.current_style(),
                                                         top, "m1_all", Rect{0, 0, 10, 10}, ctx);
  REQUIRE(c.ok());
  CHECK(c.value().covered == 4);
  CHECK(c.value().total == 100);
}

TEST_CASE("Coverage is rounded to single precision as Magic returns a float",
          "[cap:tapeout-fill-and-density][req:Window coverage measurement]") {
  const CoverageArea third{1, 3};
  CHECK(third.value() == 1.0F / 3.0F);
  CHECK(static_cast<double>(third.value()) != 1.0 / 3.0);
  // Sums past 32 bits stay exact until the float conversion.
  const CoverageArea big{std::int64_t{3} << 40, std::int64_t{4} << 40};
  CHECK(big.value() == 0.75F);
  CHECK(CoverageArea{5, 0}.value() == 0.0F);
}

TEST_CASE("Coverage needs an output style and a known layer",
          "[cap:tapeout-fill-and-density][req:Window coverage measurement]") {
  DensityFixture f;
  db::CellDef& top = f.cell("top");
  f.ed.mask.output_styles.current.reset();
  const diag::Outcome<float> none = coverage(f.ed, top, "m1_all", Rect{0, 0, 10, 10}, true);
  REQUIRE_FALSE(none.ok());
  CHECK(none.error().code == "MASK-GEN-002");
  f.select_density();
  const diag::Outcome<float> bad = coverage(f.ed, top, "nope", Rect{0, 0, 10, 10}, true);
  REQUIRE_FALSE(bad.ok());
  CHECK(bad.error().code == "MASK-GEN-001");
}

TEST_CASE("The density style is loaded without changing the session's style",
          "[cap:tapeout-fill-and-density][req:Window coverage measurement]") {
  DensityFixture f;
  const auto style = density_style(f.ed, "density", true);
  REQUIRE(style.ok());
  CHECK(style.value()->name == "density");
  CHECK(f.ed.mask.output_styles.current == 0);
  const auto unknown = density_style(f.ed, "nope", true);
  REQUIRE_FALSE(unknown.ok());
  CHECK(unknown.error().code == "MASK-STYLE-006");
}

}  // namespace hefesto::tapeout::fill::test
