// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The estimate plane (capability router-maze "Cost estimation";
// m10-plot-route tasks.md 10.3).
//
// Owner: MZ.

#include <catch2/catch_test_macros.hpp>

#include "maze_fixture.hpp"
#include "route/maze/estimate.hpp"

using namespace hefesto;
using namespace hefesto::route::maze::detail;
using route::maze::test::MazeFixture;

#define EST_REQ "[cap:router-maze][req:Cost estimation]"

namespace {

constexpr db::Rect kBounds{-1000000, -1000000, 1000000, 1000000};

EstimatePlane plane_with(std::initializer_list<std::pair<db::Rect, tech::TileType>> tiles, int h, int v) {
  StripPlane painted(false);
  for (const auto& [r, type] : tiles) {
    painted.paint(r, max_row(type));
  }
  EstimatePlane plane;
  plane.build(painted, h, v, kBounds);
  return plane;
}

}  // namespace

TEST_CASE("open-field estimate", EST_REQ) {
  const EstimatePlane p = plane_with({{{100, 50, 101, 51}, kEstDest}}, 1, 2);
  CHECK(p.estimate({0, 0}) == 100 * 1 + 50 * 2);
  CHECK(p.estimate({100, 50}) == 0);
}

TEST_CASE("straight-shot estimate", EST_REQ) {
  const EstimatePlane p = plane_with({{{100, 50, 101, 51}, kEstDest}}, 1, 2);
  CHECK(p.estimate({0, 50}) == 100);
  bool found = false;
  for (const auto& t : p.tiles()) {
    if (t.rect.x1 == 100 && t.rect.y0 == 50 && t.rect.y1 == 51) {
      found = true;
      CHECK(t.rect.x0 < -1000000);
    }
  }
  CHECK(found);
}

TEST_CASE("subcell detour", EST_REQ) {
  const EstimatePlane p = plane_with({{{40, -50, 60, 50}, kEstSubcell}, {{100, 0, 101, 1}, kEstDest}}, 1, 1);
  CHECK(p.estimate({0, 0}) == 199);
}

TEST_CASE("estimation off leaves subcells and fences out", EST_REQ) {
  MazeFixture f(route::maze::test::kM1Only);
  f.paint({0, 0, 4, 4}, "metal1");
  f.paint({100, 0, 104, 4}, "metal1");
  REQUIRE(db::paint(*f.root, *f.tech, {40, -50, 60, 50}, tech::kFence).ok());
  for (const bool estimate : {true, false}) {
    INFO("estimate " << estimate);
    f.style.estimate = estimate;
    route::maze::RouteRequest req = f.route_request({0, 0}, {100, 0, 104, 4}, "metal1");
    req.controls.keep_estimates = true;
    const route::maze::RouteResult r = route::maze::route(req);
    INFO("result " << static_cast<int>(r.code) << ", " << r.estimates.size() << " estimate tiles");
    bool fence = false;
    for (const auto& t : r.estimates) {
      fence = fence || t.type == kEstFence;
    }
    CHECK(fence == estimate);
  }
}

TEST_CASE("estimate tiles come in enumeration order with trimmed estimators", EST_REQ) {
  const EstimatePlane p = plane_with({{{100, 50, 101, 51}, kEstDest}}, 1, 2);
  const auto tiles = p.tiles();
  REQUIRE_FALSE(tiles.empty());
  // DBSrPaintArea starts at the top-left tile and walks right, then down.
  CHECK(tiles.front().rect.y1 >= tiles.back().rect.y1);
  for (const auto& t : tiles) {
    if (t.type == kEstDest) {
      CHECK(t.h_cost == 0);
      CHECK(t.v_cost == 0);
    }
    CHECK(t.estimates.size() <= 8);
  }
}
