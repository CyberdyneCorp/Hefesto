// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The engine interface and its limits (capability router-maze "Maze router
// engine interface", "Maze search safety and limits", "Path to paint
// conversion"; m10-plot-route tasks.md 10.1).
//
// Owner: MZ.

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>
#include <thread>

#include "maze_fixture.hpp"
#include "route/maze/arith.hpp"

using namespace hefesto;
using route::maze::test::MazeFixture;
namespace maze = hefesto::route::maze;

#define IFACE_REQ "[cap:router-maze][req:Maze router engine interface]"
#define SAFETY_REQ "[cap:router-maze][req:Maze search safety and limits]"
#define PAINT_REQ "[cap:router-maze][req:Path to paint conversion]"

namespace {

// metal1 terminals 100 apart with a metal1 wall between them.
MazeFixture walled(std::string_view mzrouter = route::maze::test::kM1M2, bool compat = true) {
  MazeFixture f(mzrouter, compat);
  f.paint({0, 0, 4, 4}, "metal1");
  f.paint({100, 0, 104, 4}, "metal1");
  f.paint({50, -40, 54, 40}, "metal1");
  return f;
}

// The route layer of nightly run 52043769485's fuzz_maze_route timeout: an
// hCost of 6234256 against a vCost of 1. The start's bloom budget is the
// initial estimate (100 x 6234256), so one straight run heads down the plane
// with a lazy blockage generation every bounds increment (2 x 90).
constexpr std::string_view kHugeHCost =
    "style irouter\n"
    "layer m1 6234256 1 256 1\n";

int count_code(const maze::RouteResult& r, std::string_view code, std::string_view text) {
  int n = 0;
  for (const auto& m : r.messages) {
    n += m.code == code && m.text.find(text) != std::string::npos ? 1 : 0;
  }
  return n;
}

}  // namespace

TEST_CASE("a request without a layout fails with ROUTE-MZ-001", IFACE_REQ) {
  const maze::RouteResult result = maze::route(maze::RouteRequest{});
  CHECK(result.code == maze::ResultCode::failure);
  CHECK(result.paint.empty());
  REQUIRE(result.messages.size() == 1);
  CHECK(result.messages[0].code == "ROUTE-MZ-001");
}

TEST_CASE("an open route succeeds and paints metal", IFACE_REQ) {
  MazeFixture f;
  f.paint({0, 0, 4, 4}, "metal1");
  f.paint({100, 0, 104, 4}, "metal1");
  const maze::RouteResult result = maze::route(f.route_request({0, 0}, {100, 0, 104, 4}, "metal1"));
  REQUIRE(result.code == maze::ResultCode::success);
  CHECK_FALSE(result.paint.empty());
  CHECK(result.path.size() >= 2);
  CHECK(result.stats.blooms > 0);
  CHECK(result.stats.end_reason == maze::EndReason::complete);
  CHECK(result.initial_estimate > 0);
}

TEST_CASE("two sessions route at once with identical results", IFACE_REQ) {
  const MazeFixture f = walled();
  const maze::RouteRequest req = f.route_request({0, 0}, {100, 0, 104, 4}, "metal1");
  const maze::RouteResult alone = maze::route(req);
  maze::RouteResult a;
  maze::RouteResult b;
  std::thread ta([&] { a = maze::route(req); });
  std::thread tb([&] { b = maze::route(req); });
  ta.join();
  tb.join();
  for (const maze::RouteResult* r : {&a, &b}) {
    CHECK(r->code == alone.code);
    CHECK(r->cost == alone.cost);
    REQUIRE(r->path.size() == alone.path.size());
    for (std::size_t i = 0; i < r->path.size(); ++i) {
      CHECK(r->path[i].point == alone.path[i].point);
    }
    REQUIRE(r->paint.size() == alone.paint.size());
    CHECK(r->stats.blooms == alone.stats.blooms);
  }
}

TEST_CASE("bloom limit ends the search deterministically", IFACE_REQ) {
  MazeFixture f = walled();
  f.style.bloom_limit = 3;
  const maze::RouteRequest req = f.route_request({0, 0}, {100, 0, 104, 4}, "metal1");
  const maze::RouteResult first = maze::route(req);
  const maze::RouteResult second = maze::route(req);
  CHECK(first.stats.end_reason == maze::EndReason::bloom_limit);
  CHECK(first.stats.blooms == 4);  // stops at the first selection after the count exceeds the limit
  CHECK(first.code == second.code);
  CHECK(first.cost == second.cost);
  CHECK(first.stats.points_processed == second.stats.points_processed);
  bool reported = false;
  for (const auto& m : first.messages) {
    reported = reported || (m.code == "ROUTE-MZ-006" && m.text == "Bloom limit (3) hit.");
  }
  CHECK(reported);
  CHECK((first.code == maze::ResultCode::success || first.code == maze::ResultCode::failure));
}

TEST_CASE("cancellation ends the route as an interrupt", IFACE_REQ) {
  const MazeFixture f = walled();
  maze::RouteRequest req = f.route_request({0, 0}, {100, 0, 104, 4}, "metal1");
  std::atomic<bool> cancel{true};
  req.controls.cancel = &cancel;
  const maze::RouteResult result = maze::route(req);
  CHECK(result.code == maze::ResultCode::interrupted);
  CHECK(result.paint.empty());
}

TEST_CASE("memory limit reached", SAFETY_REQ) {
  const MazeFixture f = walled();
  maze::RouteRequest req = f.route_request({0, 0}, {100, 0, 104, 4}, "metal1");
  req.controls.search_memory_limit = 1024;
  const maze::RouteResult result = maze::route(req);
  CHECK(result.stats.end_reason == maze::EndReason::memory_limit);
  CHECK((result.code == maze::ResultCode::interrupted || result.code == maze::ResultCode::best_before_interrupt));
  bool named = false;
  for (const auto& m : result.messages) {
    named = named || (m.code == "ROUTE-MZ-002" && m.text.find("1024") != std::string::npos);
  }
  CHECK(named);
  CHECK(result.stats.memory_peak > 1024);
}

TEST_CASE("memory limit defaults per platform", SAFETY_REQ) {
  CHECK(maze::kDefaultSearchMemoryDesktop == std::size_t{1} << 30);
  CHECK(maze::kDefaultSearchMemoryIpados == std::size_t{256} << 20);
}

TEST_CASE("regression: a request without a memory setting gets the desktop limit", SAFETY_REQ) {
  // The run controls defaulted to no limit, so a caller that left the field
  // unset routed without the Q-LEGACY-48 bound.
  CHECK(maze::RunControls{}.search_memory_limit == maze::kDefaultSearchMemoryDesktop);
  CHECK(maze::RouteRequest{}.controls.search_memory_limit == maze::kDefaultSearchMemoryDesktop);
}

TEST_CASE("regression: the memory limit is checked before the search starts", SAFETY_REQ) {
  // The planes built by prepare_search (blockage, bounds, estimate) were
  // first counted at the first bloom; a crafted layout could grow them
  // without bound before that.
  const MazeFixture f = walled();
  maze::RouteRequest req = f.route_request({0, 0}, {100, 0, 104, 4}, "metal1");
  req.controls.search_memory_limit = 1024;
  route::maze::test::Engine e(req);
  e.init_route();
  e.add_dest({100, 0, 104, 4}, f.type("metal1"));
  e.add_start({0, 0}, f.type("metal1"));
  CHECK_FALSE(e.prepare_search());
  const maze::RouteResult& result = route::maze::test::EngineTestAccess::result(e);
  CHECK(result.code == maze::ResultCode::interrupted);
  CHECK(result.stats.end_reason == maze::EndReason::memory_limit);
  int reported = 0;
  for (const auto& m : result.messages) {
    reported += m.code == "ROUTE-MZ-002" ? 1 : 0;
  }
  CHECK(reported == 1);
}

TEST_CASE("blockage generation limit defaults (Q-LEGACY-153)", SAFETY_REQ) {
  CHECK(maze::kDefaultBlockageGenerations == std::int64_t{1} << 16);
  CHECK(maze::RunControls{}.blockage_generation_limit == maze::kDefaultBlockageGenerations);
  CHECK(maze::RouteRequest{}.controls.blockage_generation_limit == maze::kDefaultBlockageGenerations);
}

TEST_CASE("regression: a straight run across the plane ends at the blockage generation limit", SAFETY_REQ) {
  // fuzz_maze_route timed out (nightly run 52043769485): 262,069 lazy
  // generations in one bloom before the harness's 32 MiB memory limit.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << (compat ? "ON" : "OFF"));
    const MazeFixture f = walled(kHugeHCost, compat);
    maze::RouteRequest req = f.route_request({0, 0}, {100, 0, 104, 4}, "metal1");
    req.controls.blockage_generation_limit = 1000;
    const maze::RouteResult result = maze::route(req);
    CHECK(result.stats.end_reason == maze::EndReason::generation_limit);
    CHECK((result.code == maze::ResultCode::interrupted || result.code == maze::ResultCode::best_before_interrupt));
    CHECK(result.stats.final_counts.block_gen_calls == 1000);
    CHECK(count_code(result, "ROUTE-MZ-009", "Blockage generation limit (1000) reached.") == 1);
  }
}

TEST_CASE("regression: the default blockage generation limit ends the straight run", SAFETY_REQ) {
  const MazeFixture f = walled(kHugeHCost);
  const maze::RouteResult result = maze::route(f.route_request({0, 0}, {100, 0, 104, 4}, "metal1"));
  CHECK(result.stats.end_reason == maze::EndReason::generation_limit);
  CHECK(result.stats.final_counts.block_gen_calls == maze::kDefaultBlockageGenerations);
  CHECK(count_code(result, "ROUTE-MZ-009", "(65536)") == 1);
}

TEST_CASE("a route far below the blockage generation limit is unchanged by it", SAFETY_REQ) {
  const MazeFixture f = walled();
  maze::RouteRequest req = f.route_request({0, 0}, {100, 0, 104, 4}, "metal1");
  const maze::RouteResult bounded = maze::route(req);
  req.controls.blockage_generation_limit = 0;  // no limit
  const maze::RouteResult unbounded = maze::route(req);
  REQUIRE(bounded.code == maze::ResultCode::success);
  CHECK(bounded.stats.final_counts.block_gen_calls < 100);
  CHECK(bounded.path.size() == unbounded.path.size());
  CHECK(bounded.cost == unbounded.cost);
  CHECK(bounded.paint.size() == unbounded.paint.size());
  CHECK(count_code(bounded, "ROUTE-MZ-009", "") == 0);
}

TEST_CASE("cost arithmetic saturates", SAFETY_REQ) {
  using namespace hefesto::route::maze::detail;
  constexpr Cost kMax = std::numeric_limits<Cost>::max();
  CHECK(sat_add(kMax, 1) == kMax);
  CHECK(sat_mul(kMax / 2, 3) == kMax);
  CHECK(sat_sub(std::numeric_limits<Cost>::min(), 1) == std::numeric_limits<Cost>::min());
  CHECK(sat_mul(std::int64_t{1} << 40, std::int64_t{1} << 30) == kMax);
}

TEST_CASE("fence start parity message is returned, nothing else changes", SAFETY_REQ) {
  // Q-LEGACY-38: Magic leaves undo disabled; the engine returns the message.
  MazeFixture f;
  f.paint({0, 0, 4, 4}, "metal1");
  f.paint({100, 0, 104, 4}, "metal1");
  f.paint({200, 0, 204, 4}, "metal1");
  REQUIRE(db::paint(*f.root, *f.tech, {-10, -10, 20, 20}, hefesto::tech::kFence).ok());
  maze::RouteRequest req = f.route_request({0, 0}, {100, 0, 104, 4}, "metal1");
  req.starts.push_back(maze::StartTerm{{200, 0}, f.type("metal1")});
  const maze::RouteResult result = maze::route(req);
  bool told = false;
  for (const auto& m : result.messages) {
    told = told || m.text == "Start points on both sides of fence.  Arbitrarily choosing those inside fence.";
  }
  CHECK(told);
}

TEST_CASE("horizontal segment paint", PAINT_REQ) {
  // Terminals wider than the wire: a destination exactly one wire width
  // wide has no destination label (mzDestAreaFunc shrinks it by the width).
  MazeFixture f(route::maze::test::kM1Only);
  f.paint({0, 0, 4, 4}, "metal1");
  f.paint({20, 0, 24, 4}, "metal1");
  const maze::RouteResult result = maze::route(f.route_request({0, 0}, {20, 0, 24, 4}, "metal1"));
  REQUIRE(result.code == maze::ResultCode::success);
  bool covered = false;
  for (const auto& [type, rect] : route::maze::test::home_paint(result, *f.tech)) {
    covered = covered || (type == f.type("metal1") && rect.x0 <= 3 && rect.x1 >= 20 && rect.y1 - rect.y0 == 3);
  }
  CHECK(covered);
}

TEST_CASE("copy_result paints the result into a cell", PAINT_REQ) {
  MazeFixture f;
  f.paint({0, 0, 4, 4}, "metal1");
  f.paint({100, 0, 104, 4}, "metal1");
  const maze::RouteResult result = maze::route(f.route_request({0, 0}, {100, 0, 104, 4}, "metal1"));
  REQUIRE(result.code == maze::ResultCode::success);
  db::CellDef target("t", f.tech->plane_count());
  REQUIRE(maze::copy_result(result, *f.tech, db::kIdentity, target).ok());
  bool any = false;
  target.plane(f.tech->home_plane(f.type("metal1")).value())
      .enumerate(db::whole_plane(), hefesto::tech::TypeMask::of(f.type("metal1")), [&](const db::TileView&) {
        any = true;
        return false;
      });
  CHECK(any);
}

TEST_CASE("regression: a bounds increment of zero still ends the search", SAFETY_REQ) {
  // Q-LEGACY-114: with increment 0 every blockage generation covers nothing
  // and Magic's coverage loop never ends; the engine uses 1.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    MazeFixture f = walled();
    f.magic_compat = compat;
    f.style.bounds_increment = 0;
    f.style.bloom_limit = 200;  // bounds the test itself should the clamp regress
    const maze::RouteResult result = maze::route(f.route_request({0, 0}, {100, 0, 104, 4}, "metal1"));
    CHECK(result.code == maze::ResultCode::success);
    CHECK(result.stats.end_reason == maze::EndReason::complete);
  }
}

TEST_CASE("connected-tile marks live in one route call", SAFETY_REQ) {
  // Q-LEGACY-113: Magic keeps the marks in the layout's tiles, so a second
  // route with endpoint expansion skips the tiles the first one marked.
  MazeFixture f = walled();
  f.style.expand_endpoints = true;
  const maze::RouteRequest req = f.route_request({0, 0}, {100, 0, 104, 4}, "metal1");
  const maze::RouteResult first = maze::route(req);
  const maze::RouteResult second = maze::route(req);
  REQUIRE(first.code == maze::ResultCode::success);
  CHECK(second.code == first.code);
  CHECK(second.cost == first.cost);
  CHECK(second.paint.size() == first.paint.size());
}
