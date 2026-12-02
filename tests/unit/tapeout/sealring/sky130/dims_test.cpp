// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// "sky130 seal ring dimensions" (Q-TAPEOUT-12: replicated in both modes):
// the spec's scenarios with their arithmetic, Python's round() at the ties,
// and the rounding table of tools/golden/gen_sky130_round_table.py (10 000
// decimals, Python float arithmetic), which must hold on every CI platform
// (design D15).
// Owner: SKY.

#include <catch2/catch_test_macros.hpp>

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "hefesto/tapeout/sealring/recipe/recipe.hpp"
#include "hefesto/tapeout/sealring/sky130/sky130.hpp"
#include "sealring_fixture.hpp"

namespace sr = hefesto::tapeout::sealring;
namespace sky = hefesto::tapeout::sealring::sky130;

TEST_CASE("1 mm square chip", "[cap:tapeout-seal-ring][req:sky130 seal ring dimensions]") {
  // fwidth = 1000 + 12 = 1012; swidth = round(101200.0) = 101200; dwidth =
  // trunc(202400.0) = 202400; qwidth = round(50600.0) = 50600; nslotsX =
  // trunc((1012 - 25) / 25) - 1 = trunc(39.48) - 1 = 38.
  const sky::Sky130Dims d = sky::sky130_dims(1000, 1000, false);
  CHECK(d.fwidth == 1012.0);
  CHECK(d.swidth == 101200);
  CHECK(d.swidthx5 == 506000);
  CHECK(d.dwidth == 202400);
  CHECK(d.qwidth == 50600);
  CHECK(d.nslots_x == 38);
  CHECK(d.sheight == 101200);
  CHECK(d.nslots_y == 38);
  CHECK(d.aligned());
}

TEST_CASE("Outer dimensions", "[cap:tapeout-seal-ring][req:sky130 seal ring dimensions]") {
  // -outer 2932 x 3532: W = 2932 - 12 = 2920, H = 3532 - 12 = 3520, so
  // fwidth = 2932, fheight = 3532, as for 2920 x 3520 without -outer.
  const sky::Sky130Dims outer = sky::sky130_dims(2932, 3532, true);
  const sky::Sky130Dims inner = sky::sky130_dims(2920, 3520, false);
  CHECK(outer.fwidth == 2932.0);
  CHECK(outer.fheight == 3532.0);
  CHECK(outer.swidth == inner.swidth);
  CHECK(outer.dheight == inner.dheight);
  CHECK(outer.swidth == 293200);
  CHECK(outer.dheight == 706400);
  CHECK(outer.nslots_x == 115);  // trunc(2907 / 25) - 1
  CHECK(outer.nslots_y == 139);  // trunc(3507 / 25) - 1
}

TEST_CASE("round half to even as Python's round()", "[cap:tapeout-seal-ring][req:sky130 seal ring dimensions]") {
  CHECK(sky::round_half_even(0.5) == 0.0);
  CHECK(sky::round_half_even(1.5) == 2.0);
  CHECK(sky::round_half_even(2.5) == 2.0);
  CHECK(sky::round_half_even(-0.5) == -0.0);
  CHECK(sky::round_half_even(-1.5) == -2.0);
  CHECK(sky::round_half_even(101200.5) == 101200.0);
  CHECK(sky::round_half_even(101201.5) == 101202.0);
  CHECK(sky::round_half_even(101200.49999999999) == 101200.0);
  CHECK(sky::round_half_even(4503599627370497.0) == 4503599627370497.0);  // 2^52 + 1: already an integer
  // An on-grid size that is an odd multiple of 5 nm: 1000.005 µm gives
  // f*100 = 101200.5 -> 101200 (even) and f*200 = 202401, one unit off
  // (the reference's 5 nm quadrant overlap, Q-TAPEOUT-12).
  const sky::Sky130Dims d = sky::sky130_dims(1000.005, 1000, false);
  CHECK(d.swidth == 101200);
  CHECK(d.dwidth == 202401);
  CHECK_FALSE(d.aligned());
}

TEST_CASE("rounding table of 10 000 decimals", "[cap:tapeout-seal-ring][req:sky130 seal ring dimensions]") {
  std::ifstream in(std::string{HEFESTO_TEST_DATA_DIR} + "/sky130/data/round_table.csv");
  REQUIRE(in);
  std::size_t rows = 0;
  std::size_t misaligned = 0;
  for (std::string line; std::getline(in, line);) {
    if (line.empty() || line.front() == '#') {
      continue;
    }
    std::vector<std::string> f;
    std::stringstream fields(line);
    for (std::string field; std::getline(fields, field, ',');) {
      f.push_back(field);
    }
    REQUIRE(f.size() == 6);
    INFO(line);
    const auto w = sr::parse_decimal(f[0]);
    REQUIRE(w.ok());
    const sky::Sky130Dims d = sky::sky130_dims(w.value().to_double(), w.value().to_double(), f[1] == "1");
    CHECK(d.swidth == std::stoll(f[2]));
    CHECK(d.dwidth == std::stoll(f[3]));
    CHECK(d.qwidth == std::stoll(f[4]));
    CHECK(d.nslots_x == std::stoll(f[5]));
    misaligned += d.dwidth != 2 * d.swidth ? 1U : 0U;
    ++rows;
  }
  CHECK(rows == 10'000);
  CHECK(misaligned > 0);  // the table exercises both rounding rules
}
