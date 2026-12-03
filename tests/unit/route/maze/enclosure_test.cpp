// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The walled-in destination (capability router-maze "Maze search safety
// and limits"; Q-LEGACY-130, LEG-MZ-25) and the constant-time
// search-memory account of the blockage planes (Q-LEGACY-48;
// m10-plot-route tasks.md 10.6, round 4).
//
// Owner: MZ.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <atomic>
#include <chrono>
#include <future>
#include <random>

#include "maze_fixture.hpp"

using namespace hefesto;
using route::maze::test::MazeFixture;
namespace maze = hefesto::route::maze;
namespace detail = hefesto::route::maze::detail;

#define SAFETY_REQ "[cap:router-maze][req:Maze search safety and limits]"
#define LAZY_REQ "[cap:router-maze][req:Lazy blockage generation]"

namespace {

// LEG-MZ-25's terminals on the test technology: A at the origin, C walled
// in by a metal1 ring under a metal2 cover, D walled in the same way.
// `gap`: leave an opening in C's ring (the destination is reachable).
MazeFixture walled_in(bool compat, bool gap = false) {
  MazeFixture f(route::maze::test::kM1M2, compat);
  f.paint({0, 0, 4, 4}, "metal1");      // A
  f.paint({100, 0, 104, 4}, "metal1");  // B
  f.paint({200, 0, 204, 4}, "metal1");  // C
  f.paint({194, -6, 210, -4}, "metal1");
  f.paint({194, 8, 210, 10}, "metal1");
  f.paint({194, -4, 196, 8}, "metal1");
  if (!gap) {
    f.paint({208, -4, 210, 8}, "metal1");
    f.paint({190, -10, 214, 14}, "metal2");
  }
  f.paint({300, 0, 304, 4}, "metal1");  // D
  f.paint({294, -6, 310, -4}, "metal1");
  f.paint({294, 8, 310, 10}, "metal1");
  f.paint({294, -4, 296, 8}, "metal1");
  f.paint({308, -4, 310, 8}, "metal1");
  f.paint({290, -10, 314, 14}, "metal2");
  return f;
}

// A at the origin and C inside a metal1 ring 160 units wide under a
// metal2 cover: with boundsIncrement 1 the first blockage around C is a
// few units wide, so the ring's inside is not generated before the first
// bloom. `gap`: no right wall and no cover (the destination is reachable).
MazeFixture wide_ring(bool compat, bool gap = false) {
  MazeFixture f(route::maze::test::kM1M2, compat);
  f.style.bounds_increment = 1;
  f.paint({0, 0, 4, 4}, "metal1");      // A
  f.paint({200, 0, 204, 4}, "metal1");  // C
  f.paint({118, -82, 282, -80}, "metal1");
  f.paint({118, 84, 282, 86}, "metal1");
  f.paint({118, -80, 120, 84}, "metal1");
  if (!gap) {
    f.paint({280, -80, 282, 84}, "metal1");
    f.paint({114, -86, 286, 90}, "metal2");
  }
  return f;
}

// Runs the route under a wall-clock deadline: on timeout the route is
// cancelled (so the test ends) and the test fails.
maze::RouteResult route_with_deadline(maze::RouteRequest req) {
  std::atomic<bool> cancel{false};
  req.controls.cancel = &cancel;
  auto pending = std::async(std::launch::async, [&req] { return maze::route(req); });
  const bool finished = pending.wait_for(std::chrono::seconds(10)) == std::future_status::ready;
  if (!finished) {
    cancel.store(true);
  }
  maze::RouteResult result = pending.get();
  CHECK(finished);
  return result;
}

}  // namespace

TEST_CASE("regression: a walled-in destination ends the search without a bloom limit", SAFETY_REQ) {
  // LEG-MZ-25's A to C: the estimate is finite (Magic's estimate plane sees
  // no mask data), so without a bloom limit the search grew its blockage
  // bounds once per bloom and never ended, in both modes.
  const bool compat = GENERATE(true, false);
  INFO("magic-compat " << compat);
  const MazeFixture f = walled_in(compat);
  REQUIRE(f.style.bloom_limit == 0);
  const maze::RouteResult result = route_with_deadline(f.route_request({0, 0}, {200, 0, 204, 4}, "metal1"));
  CHECK(result.code == maze::ResultCode::failure);
  CHECK(result.stats.end_reason == maze::EndReason::enclosed);
  CHECK(result.stats.blooms == 0);
  CHECK(result.paint.empty());
  CHECK(result.initial_estimate > 0);
  CHECK(result.initial_estimate < route::maze::detail::kCostMax);
}

TEST_CASE("a destination with an opening in its wall is still routed", SAFETY_REQ) {
  const bool compat = GENERATE(true, false);
  INFO("magic-compat " << compat);
  const MazeFixture f = walled_in(compat, true);
  const maze::RouteResult result = route_with_deadline(f.route_request({0, 0}, {200, 0, 204, 4}, "metal1"));
  CHECK(result.code == maze::ResultCode::success);
  CHECK(result.stats.end_reason == maze::EndReason::complete);
  CHECK_FALSE(result.paint.empty());
}

TEST_CASE("regression: a walled-in destination past the first blockage ends the search", SAFETY_REQ) {
  // With boundsIncrement 1 the first blockage around C is a few units
  // wide, so the flood before the first bloom reaches ungenerated area
  // inside the ring and gives no answer. The search used to run on until the
  // memory limit or forever; the later check generates the blockage over
  // the flood's frontier on a copy of the planes and ends it, both modes.
  const bool compat = GENERATE(true, false);
  INFO("magic-compat " << compat);
  const MazeFixture f = wide_ring(compat);
  const maze::RouteResult result = route_with_deadline(f.route_request({0, 0}, {200, 0, 204, 4}, "metal1"));
  CHECK(result.code == maze::ResultCode::failure);
  CHECK(result.stats.end_reason == maze::EndReason::enclosed);
  CHECK(result.stats.blooms >= 1024);
  CHECK(result.paint.empty());
}

TEST_CASE("an open destination past the first blockage is still routed", SAFETY_REQ) {
  // The later check runs on a copy of the planes: the search's own
  // blockage is never generated early, so its route is unchanged.
  const bool compat = GENERATE(true, false);
  INFO("magic-compat " << compat);
  const MazeFixture f = wide_ring(compat, true);
  const maze::RouteResult result = route_with_deadline(f.route_request({0, 0}, {200, 0, 204, 4}, "metal1"));
  CHECK(result.code == maze::ResultCode::success);
  CHECK(result.stats.end_reason == maze::EndReason::complete);
  CHECK_FALSE(result.paint.empty());
}

TEST_CASE("a walled-in start still ends as an exhausted search", SAFETY_REQ) {
  // LEG-MZ-25's D to B: the start's own search runs out of points (Magic:
  // 20 blooms, Route failure); the destination is open, so the check does
  // not decide.
  const MazeFixture f = walled_in(true);
  const maze::RouteResult result = route_with_deadline(f.route_request({300, 0}, {100, 0, 104, 4}, "metal1"));
  CHECK(result.code == maze::ResultCode::failure);
  CHECK(result.stats.end_reason == maze::EndReason::exhausted);
  CHECK(result.stats.blooms > 0);
}

TEST_CASE("the label planes keep their tile count exact without recounting", LAZY_REQ SAFETY_REQ) {
  // The search-memory account used to recount every tile of every plane
  // after each lazy blockage generation (quadratic in the search). The
  // planes now keep the count as they are painted.
  for (const bool vertical : {false, true}) {
    detail::StripPlane plane(vertical);
    std::mt19937 rng(7);
    std::uniform_int_distribution<int> coord(-200, 200);
    std::uniform_int_distribution<int> size(1, 40);
    std::uniform_int_distribution<int> label(0, 12);
    for (int i = 0; i < 400; ++i) {
      const int x = coord(rng);
      const int y = coord(rng);
      plane.paint(db::Rect{x, y, x + size(rng), y + size(rng)},
                  detail::max_row(static_cast<tech::TileType>(label(rng))));
      REQUIRE(plane.tile_count() == plane.counted_tiles());
    }
    plane.paint(db::Rect{-1000, -1000, 1000, 1000}, detail::max_row(detail::kFree));
    CHECK(plane.tile_count() == plane.counted_tiles());
  }
}

TEST_CASE("the search-memory account of the planes matches a full count", SAFETY_REQ) {
  const MazeFixture f = walled_in(true, true);
  const maze::RouteRequest req = f.route_request({0, 0}, {200, 0, 204, 4}, "metal1");
  detail::Engine e(req);
  e.init_route();
  e.add_dest({200, 0, 204, 4}, f.type("metal1"));
  e.add_start({0, 0}, f.type("metal1"));
  REQUIRE(e.prepare_search());
  e.search_and_convert();
  std::size_t tiles = e.h_bounds().counted_tiles() + e.v_bounds().counted_tiles();
  for (const detail::EngineType& t : e.route_types()) {
    tiles += t.h.counted_tiles() + t.v.counted_tiles();
  }
  CHECK(detail::EngineTestAccess::plane_bytes(e) == tiles * detail::EngineTestAccess::tile_bytes());
  CHECK(e.result().stats.final_counts.block_gen_calls > 1);
}

TEST_CASE("regression: the account of a blockage generation visits no tile", SAFETY_REQ) {
  // It recounted every plane after each generation: the work grew with the
  // planes, so a long search was quadratic (LEG-MZ-25).
  const MazeFixture f = walled_in(true, true);
  const maze::RouteRequest req = f.route_request({0, 0}, {200, 0, 204, 4}, "metal1");
  detail::Engine e(req);
  e.init_route();
  e.add_dest({200, 0, 204, 4}, f.type("metal1"));
  e.add_start({0, 0}, f.type("metal1"));
  REQUIRE(e.prepare_search());
  const auto visited = [&e] {
    std::uint64_t n = e.h_bounds().visited_tiles() + e.v_bounds().visited_tiles();
    for (const detail::EngineType& t : e.route_types()) {
      n += t.h.visited_tiles() + t.v.visited_tiles();
    }
    return n;
  };
  const std::uint64_t before = visited();
  (void)detail::EngineTestAccess::plane_bytes(e);  // account_planes()
  CHECK(visited() == before);
}
