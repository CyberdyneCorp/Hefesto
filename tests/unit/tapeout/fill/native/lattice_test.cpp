// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The site lattice of the native fill on hand-computed windows (tasks.md
// 8.1): site positions, legality against an obstruction, row-major
// placement up to the target and overlapping windows.
//
// Owner: NATIVE.

#include <catch2/catch_test_macros.hpp>

#include <vector>

#include "hefesto/tapeout/fill/native/native.hpp"

namespace fill = hefesto::tapeout::fill;
namespace db = hefesto::db;

namespace {
constexpr const char* kNative = "[cap:tapeout-fill-and-density][req:Native fill for KLayout-only PDKs]";
}

TEST_CASE("the lattice is anchored at the region's corner, half a space in", kNative) {
  // Cell 20, pitch 50: margins of 15, so x = 15 and 65 in a 100 wide region.
  const fill::SiteGrid grid(db::Rect{1000, -200, 1100, -100}, 20, 50);
  CHECK(grid.columns() == 2);
  CHECK(grid.rows() == 2);
  CHECK(grid.cell(0, 0) == db::Rect{1015, -185, 1035, -165});
  CHECK(grid.cell(1, 1) == db::Rect{1065, -135, 1085, -115});
  CHECK(fill::SiteGrid::site_count(db::Rect{1000, -200, 1100, -100}, 20, 50) == 4);
  // The last cell must end inside: 85 is the second one's end.
  CHECK(fill::SiteGrid::site_count(db::Rect{0, 0, 85, 34}, 20, 50) == 0);
  CHECK(fill::SiteGrid::site_count(db::Rect{0, 0, 85, 35}, 20, 50) == 2);
  CHECK(fill::SiteGrid::site_count(db::Rect{0, 0, 84, 35}, 20, 50) == 1);
}

TEST_CASE("a site exactly at the spacing is legal, one unit closer is not", kNative) {
  const db::Rect region{0, 0, 150, 50};  // cells at x = 15..35, 65..85, 115..135
  fill::SiteGrid at_spacing(region, 20, 50);
  at_spacing.block(db::Rect{45, 0, 55, 50}, 10);
  CHECK(at_spacing.legal(0, 0));
  CHECK(at_spacing.legal(1, 0));
  fill::SiteGrid closer(region, 20, 50);
  closer.block(db::Rect{44, 0, 56, 50}, 10);
  CHECK_FALSE(closer.legal(0, 0));
  CHECK_FALSE(closer.legal(1, 0));
  CHECK(closer.legal(2, 0));
  fill::SiteGrid touching(region, 20, 50);
  touching.block(db::Rect{35, 0, 65, 50}, 0);  // touching is not overlap
  CHECK(touching.legal(0, 0));
  CHECK(touching.legal(1, 0));
}

TEST_CASE("a window fills row-major until its target", kNative) {
  // 100 x 100, four sites of 400: 0.10 needs 1000, that is three cells.
  const db::Rect window{0, 0, 100, 100};
  CHECK(fill::area_of(window, 0.10) == 1000);
  fill::SiteGrid grid(window, 20, 50);
  const fill::WindowFill done = fill::place_window(grid, window, 0.10, 0);
  CHECK(done.area == 1200);
  CHECK(done.reached_target);
  CHECK(grid.placed_cells() == std::vector<db::Rect>{{15, 15, 35, 35}, {65, 15, 85, 35}, {15, 65, 35, 85}});

  fill::SiteGrid drawn(window, 20, 50);  // 700 drawn: one cell is enough
  CHECK(fill::place_window(drawn, window, 0.10, 700).area == 1100);
  CHECK(drawn.placed_count() == 1);

  fill::SiteGrid full(window, 20, 50);  // 0.25 needs 2500, four cells give 1600
  const fill::WindowFill low = fill::place_window(full, window, 0.25, 0);
  CHECK(low.area == 1600);
  CHECK_FALSE(low.reached_target);
}

TEST_CASE("an overlapping window counts the cells already placed in it", kNative) {
  // Windows 0..100 and 50..150; the second holds the first's x = 65 cell.
  fill::SiteGrid grid(db::Rect{0, 0, 150, 50}, 20, 50);
  CHECK(fill::place_window(grid, db::Rect{0, 0, 100, 50}, 0.16, 0).area == 800);
  CHECK(grid.placed_area(db::Rect{50, 0, 150, 50}) == 400);
  CHECK(fill::place_window(grid, db::Rect{50, 0, 150, 50}, 0.16, 0).area == 800);
  CHECK(grid.placed_count() == 3);
  CHECK(grid.placed_area(db::Rect{0, 0, 75, 25}) == 300);  // clipped: 20 x 10 and 10 x 10
}

TEST_CASE("a layer placed on another uses that layer's sites only", kNative) {
  const db::Rect region{0, 0, 150, 50};
  fill::SiteGrid base(region, 20, 50);
  base.block(db::Rect{60, 0, 90, 50}, 0);
  (void)fill::place_window(base, region, 1.0, 0);
  fill::SiteGrid upper(region, 26, 50);  // 3 larger on every side
  upper.keep_on(base);
  (void)fill::place_window(upper, region, 1.0, 0);
  CHECK(upper.placed_cells() == std::vector<db::Rect>{{12, 12, 38, 38}, {112, 12, 138, 38}});
}

TEST_CASE("an area fraction rounds up and stays exact on large windows", kNative) {
  CHECK(fill::area_of(db::Rect{0, 0, 3, 1}, 0.5) == 2);
  CHECK(fill::area_of(db::Rect{0, 0, 2'000'000'000, 2'000'000'000}, 0.35) == 1'400'000'000'000'000'000);
}
