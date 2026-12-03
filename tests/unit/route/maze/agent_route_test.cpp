// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The agent route, scaled down (capability router-maze "Derived search
// quantities", "Lazy blockage generation"; m10-plot-route tasks.md 14.2):
// a block of metal1 rails with two metal2 terminals far apart and an
// active route layer of pitch 0 (no width or spacing rule, as the derived
// sky130A style's metalrdl). Before Q-LEGACY-146 the automatic bounds
// increment was 30 times that pitch (0, used as 1), so every lazy
// blockage generation covered a few units and covering the empty layer's
// plane took one generation per few units of the block (the 200 um agent
// route never finished). One test per mode: the route completes within a
// bound on the generations and its path equals the route with the
// increment set explicitly to the non-zero pitches' value.
//
// Owner: MZ.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <limits>

#include "maze_fixture.hpp"

using namespace hefesto;
using namespace hefesto::route::maze::detail;
using route::maze::test::MazeFixture;

#define DERIVED_REQ "[cap:router-maze][req:Derived search quantities]"
#define LAZY_REQ "[cap:router-maze][req:Lazy blockage generation]"

namespace {

// metal2 and metal1 as the fixture's style; metal3 active, with no contact
// to it, its width set to 0 below.
constexpr std::string_view kWithZeroPitch =
    "style irouter\n"
    "layer m2 32 64 256 1\n"
    "layer m1 64 32 256 1\n"
    "layer m3 32 64 256 1\n"
    "contact m2c metal1 metal2 1024\n";

constexpr db::Coord kBlockWidth = 1600;
constexpr db::Coord kRowHeight = 40;
constexpr int kRows = 6;

// metal3 as a route layer of pitch 0.
void zero_metal3(MazeFixture& f) {
  const tech::TileType m3 = f.type("metal3");
  for (route::RouteLayer& l : f.style.layers) {
    if (l.route.type == m3) {
      l.route.width = 0;
      l.route.length = 0;
      std::fill(l.route.spacing.begin(), l.route.spacing.end(), 0);
      l.route.subcell_spacing = 0;
    }
  }
}

// metal1 rails at every row boundary, each with a gap (metal1 blockage
// for the generations to build), and the two metal2 terminals.
void paint_block(MazeFixture& f) {
  for (int row = 0; row <= kRows; ++row) {
    const db::Coord y = row * kRowHeight;
    const db::Coord gap = 100 + (row * 251) % (kBlockWidth - 200);
    f.paint({-20, y - 2, gap, y + 2}, "metal1");
    f.paint({gap + 20, y - 2, kBlockWidth + 20, y + 2}, "metal1");
  }
  f.paint({0, 10, 4, 14}, "metal2");
  f.paint({kBlockWidth - 4, kRows * kRowHeight - 14, kBlockWidth, kRows * kRowHeight - 10}, "metal2");
}

route::maze::RouteRequest agent_request(const MazeFixture& f) {
  return f.route_request({0, 10}, {kBlockWidth - 4, kRows * kRowHeight - 14, kBlockWidth, kRows * kRowHeight - 10},
                         "metal2");
}

// The agent route with the automatic increment, or with `increment` set.
route::maze::RouteResult agent_route(const MazeFixture& f, int increment = -1) {
  route::maze::RouteRequest req = agent_request(f);
  req.style.bounds_increment = increment;
  return route::maze::route(req);
}

// The route completes within the work bound.
void check_bounded(const route::maze::RouteResult& r) {
  REQUIRE(r.code == route::maze::ResultCode::success);
  // 30 * min(6, 7) = 180: about twenty generations cover the block; with
  // the increment 1 it took about 100,000.
  CHECK(r.stats.final_counts.block_gen_calls <= 100);
  CHECK(r.stats.memory_peak < (std::size_t{16} << 20));
}

// The path is the route's with the increment set to 180.
void check_reference(const MazeFixture& f, const route::maze::RouteResult& r) {
  const route::maze::RouteResult expected = agent_route(f, 180);
  REQUIRE(expected.code == route::maze::ResultCode::success);
  CHECK(r.cost == expected.cost);
  CHECK(r.path.size() == expected.path.size());
  CHECK(route::maze::test::home_paint(r, *f.tech) == route::maze::test::home_paint(expected, *f.tech));
}

void check_agent_route(bool magic_compat) {
  MazeFixture f(kWithZeroPitch, magic_compat);
  zero_metal3(f);
  paint_block(f);
  const route::maze::RouteResult r = agent_route(f);
  check_bounded(r);
  check_reference(f, r);
}

}  // namespace

TEST_CASE("automatic bounds increment skips a route layer of pitch 0", DERIVED_REQ) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    MazeFixture f(kWithZeroPitch, compat);
    zero_metal3(f);
    const auto req = f.request();
    Engine e(req);
    e.init_route();
    CHECK(e.bounds_increment() == 180);  // metal1 (3, 3) and metal2 (3, 4); metal3's 0 skipped
  }
}

TEST_CASE("automatic bounds increment with no layer of positive pitch", DERIVED_REQ) {
  MazeFixture f(route::maze::test::kM1Only);
  for (route::RouteLayer& l : f.style.layers) {
    l.route.width = 0;
    std::fill(l.route.spacing.begin(), l.route.spacing.end(), 0);
  }
  const auto req = f.request();
  Engine e(req);
  e.init_route();
  CHECK(e.bounds_increment() == 100);  // as with no active layer
}

TEST_CASE("route distances near INT_MAX are capped so derived quantities fit an int", DERIVED_REQ) {
  // A rescale saturates a width at INT_MAX (iroute's scaled_value); width +
  // spacing overflowed an int and the wrapped, negative pitch was skipped
  // (increment 100). The engine caps widths and spacings at
  // kMaxRouteDistance in both modes.
  constexpr int kHuge = std::numeric_limits<int>::max() - 2;
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    MazeFixture f(route::maze::test::kM1Only, compat);
    for (route::RouteLayer& l : f.style.layers) {
      l.route.width = kHuge;
      std::fill(l.route.spacing.begin(), l.route.spacing.end(), kHuge);
      l.route.subcell_spacing = kHuge;
    }
    const auto req = f.request();
    Engine e(req);
    e.init_route();
    CHECK(e.bounds_increment() == 30 * (2 * kMaxRouteDistance));
    CHECK(e.max_walk_length() == 2 * (2 * kMaxRouteDistance - 1));
  }
}

TEST_CASE("agent route over a block with a pitch-0 layer with magic-compat on", LAZY_REQ) {
  check_agent_route(true);
}

TEST_CASE("agent route over a block with a pitch-0 layer with magic-compat off", LAZY_REQ) {
  check_agent_route(false);
}
