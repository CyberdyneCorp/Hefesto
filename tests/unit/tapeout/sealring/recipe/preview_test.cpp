// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// preview() (design D4, D10, D13): the ring's outer and inner rectangles,
// corner outlines and slot pitch from the recipes' formulas, in nm, with a
// cancel token. Nothing is read or written.
// Owner: RECIPE.

#include <catch2/catch_test_macros.hpp>

#include <atomic>

#include "hefesto/db/geometry.hpp"
#include "hefesto/tapeout/sealring/recipe/recipe.hpp"
#include "sealring_fixture.hpp"

namespace sr = hefesto::tapeout::sealring;
namespace db = hefesto::db;

namespace {

sr::RingGeometry geometry(std::string_view name, std::string_view w, std::string_view h, bool outer = false) {
  const auto recipes = sr::recipes_for_name(name);
  REQUIRE(recipes.size() == 1);
  sr::RingRequest r;
  r.width = sr::parse_decimal(w).value();
  r.height = sr::parse_decimal(h).value();
  r.outer = outer;
  const auto checked = sr::validate(recipes[0], r);
  REQUIRE(checked.ok());
  const auto g = sr::preview(recipes[0], checked.value(), sr::CancelToken{});
  REQUIRE(g.ok());
  return g.value();
}

}  // namespace

TEST_CASE("Preview follows the size", "[cap:tapeout-seal-ring][req:Seal Ring dialog]") {
  // sky130 W = 2000, H = 1000: outer 2012 µm x 1012 µm (dwidth = 402400
  // units of 5 nm), inner 6 µm inside, slots every 25 µm.
  const sr::RingGeometry g = geometry("sky130A", "2000", "1000");
  CHECK(g.outer == db::Rect{0, 0, 2'012'000, 1'012'000});
  CHECK(g.inner == db::Rect{6000, 6000, 2'006'000, 1'006'000});
  CHECK(g.slot_pitch_nm == 25000);
  REQUIRE(g.preview_outline.size() == 4);
  CHECK(g.preview_outline[0] == db::Rect{0, 0, 10495, 10495});  // sr_polygon00015: 2099 units
  CHECK(g.preview_outline[3] == db::Rect{2'012'000 - 10495, 1'012'000 - 10495, 2'012'000, 1'012'000});
  // -outer: the size is the outer edge.
  CHECK(geometry("sky130A", "2932", "3532", true).outer == db::Rect{0, 0, 2'932'000, 3'532'000});
}

TEST_CASE("preview geometry of the IHP and gf180mcu recipes", "[cap:tapeout-seal-ring][req:Seal ring recipe registry]") {
  // ihp-sg13g2 W = 1000, H = 1500, E = 0: iwidth = 200000 + 2160, iheight =
  // 300000 + 2160 (5 nm units); outer iwidth + 4280, band 2140, corners 5640.
  const sr::RingGeometry ihp = geometry("ihp-sg13g2", "1000", "1500");
  CHECK(ihp.outer == db::Rect{0, 0, (202160 + 4280) * 5, (302160 + 4280) * 5});
  CHECK(ihp.inner == db::Rect{10700, 10700, (202160 + 2140) * 5, (302160 + 2140) * 5});
  CHECK(ihp.preview_outline.at(0) == db::Rect{0, 0, 28200, 28200});
  CHECK(ihp.slot_pitch_nm == 0);
  // gf180mcuD, the wafer.space 1x1 die: 3880 x 5070 µm plus 26 µm each side.
  const sr::RingGeometry gf = geometry("gf180mcuD", "3880", "5070");
  CHECK(gf.outer == db::Rect{0, 0, 3'932'000, 5'122'000});
  CHECK(gf.inner == db::Rect{26000, 26000, 3'906'000, 5'096'000});
  CHECK(gf.preview_outline.at(1) == db::Rect{3'906'000, 0, 3'932'000, 26000});
}

TEST_CASE("a cancelled preview computes nothing", "[cap:tapeout-seal-ring][req:Seal ring input limits]") {
  std::atomic<bool> newer_edit{true};
  const auto recipes = sr::recipes_for_name("sky130A");
  sr::RingRequest r;
  r.width = sr::Decimal::microns(1000);
  r.height = sr::Decimal::microns(1000);
  const auto g = sr::preview(recipes.at(0), r, sr::CancelToken{&newer_edit});
  REQUIRE_FALSE(g.ok());
  CHECK(g.error().code == "UI-INTERRUPT-001");
  newer_edit = false;
  CHECK(sr::preview(recipes.at(0), r, sr::CancelToken{&newer_edit}).ok());
}
