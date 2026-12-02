// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Die areas in integer nanometres and the wafer.space slot formula
// (tasks.md 4.3; ws-precheck scripts/klayout/check_size.py:8-16).
//
// Owner: STRUCT (openspec/changes/m13-tapeout-signoff design D3).

#include <catch2/catch_test_macros.hpp>

#include <limits>

#include "hefesto/tapeout/signoff/structure/die_area.hpp"

namespace st = hefesto::tapeout::signoff::structure;

TEST_CASE("wafer.space half slot", "[cap:tapeout-signoff-checklist][req:Boundary and size]") {
  // (3932 - 60) / 2 = 1936 um wide, 5122 um high
  CHECK(st::waferspace_slot("0p5x1") == st::DieArea{1'936'000, 5'122'000});
}

TEST_CASE("the four wafer.space slot sizes", "[cap:tapeout-signoff-checklist][req:Boundary and size]") {
  CHECK(st::waferspace_slot("1x1") == st::DieArea{3'932'000, 5'122'000});
  CHECK(st::waferspace_slot("0p5x1") == st::DieArea{1'936'000, 5'122'000});
  CHECK(st::waferspace_slot("1x0p5") == st::DieArea{3'932'000, 2'531'000});
  CHECK(st::waferspace_slot("0p5x0p5") == st::DieArea{1'936'000, 2'531'000});
  CHECK_FALSE(st::waferspace_slot("2x2"));
  CHECK_FALSE(st::waferspace_slot(""));
}

TEST_CASE("die areas truncate um * 1000 to integer nanometres",
          "[cap:tapeout-signoff-checklist][req:Boundary and size]") {
  CHECK(st::die_area_um(161.0, 111.52) == st::DieArea{161'000, 111'520});
  CHECK(st::truncate_to_nm(0.0019) == 1);
  CHECK(st::truncate_to_nm(-0.0019) == -1);
  CHECK_FALSE(st::truncate_to_nm(std::numeric_limits<double>::infinity()));
  CHECK_FALSE(st::truncate_to_nm(1e300));
}
