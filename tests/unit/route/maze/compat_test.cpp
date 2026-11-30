// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The engine's magic-compat branch points, one test per mode (capability
// router-maze "Maze router behaviour with magic-compat off"; design D5:
// Q-LEGACY-85, -87, -89; proposed Q-LEGACY-110, -112).
//
// Owner: MZ.

#include <catch2/catch_test_macros.hpp>

#include "maze_fixture.hpp"
#include "route/maze/branch_points.hpp"

using namespace hefesto;
using namespace hefesto::route::maze::detail;
using route::maze::test::MazeFixture;
namespace maze = hefesto::route::maze;

#define OFF_REQ "[cap:router-maze][req:Maze router behaviour with magic-compat off]"

namespace {

constexpr db::Rect kHuge{-100000, -100000, 100000, 100000};

// Whether prepare_search created an initial path through a contact whose
// pseudo start has orientation `orient`.
bool initial_contact_path(bool compat, char orient) {
  MazeFixture f(route::maze::test::kM1M2, compat);
  f.paint({10, 10, 20, 20}, "metal1");
  f.paint({300, 10, 310, 20}, "metal1");
  const maze::RouteRequest req = f.route_request({10, 10}, {300, 10, 310, 20}, "metal1");
  Engine e(req);
  e.init_route();
  e.add_dest({300, 10, 310, 20}, f.type("metal1"));
  e.add_start({10, 10}, f.type("metal1"));
  REQUIRE(e.prepare_search());
  for (const Path& p : e.paths()) {
    if (p.back != kNoPath && e.paths()[p.back].back == kNoPath && e.paths()[p.back].orient == orient &&
        e.paths()[p.back].layer != p.layer) {
      return true;
    }
  }
  return false;
}

// The m2contact label after blocked metal2 is painted over a metal1 node.
tech::TileType contact_label_over_node(bool compat) {
  MazeFixture f(route::maze::test::kM1M2, compat);
  const maze::RouteRequest req = f.request();
  Engine e(req);
  e.init_route();
  e.paint_block({10, 10, 40, 40}, f.type("metal1"), kHuge, kSameNode);
  e.paint_block({20, 20, 30, 30}, f.type("metal2"), kHuge, kBlocked);
  return e.route_types()[f.rt(e, "m2contact")].h.type_at({25, 25});
}

}  // namespace

TEST_CASE("initial left-right contact with magic-compat on", OFF_REQ) {
  CHECK(maze::initial_lr_contact_fits(true, 3, 0) == false);
  CHECK(maze::initial_lr_contact_fits(true, 0, 0) == true);
  CHECK_FALSE(initial_contact_path(true, 'O'));
  CHECK(initial_contact_path(true, 'X'));
}

TEST_CASE("initial left-right contact with magic-compat off", OFF_REQ) {
  CHECK(maze::initial_lr_contact_fits(false, 3, 0) == true);
  CHECK(maze::initial_lr_contact_fits(false, 0, 0) == false);
  CHECK(initial_contact_path(false, 'O'));
}

TEST_CASE("upward extension with magic-compat on", OFF_REQ) {
  // A bounds edge at 40 is nearer than the free tile's bottom at 60.
  CHECK(maze::extend_up_end_point(true, 40, 60) == 60);
}

TEST_CASE("upward extension with magic-compat off", OFF_REQ) {
  CHECK(maze::extend_up_end_point(false, 40, 60) == 40);
}

TEST_CASE("contact same-node exemption with magic-compat on", OFF_REQ) {
  CHECK(maze::contact_same_node_exempt(true, true, false));
  CHECK(contact_label_over_node(true) == kSameNode);
}

TEST_CASE("contact same-node exemption with magic-compat off", OFF_REQ) {
  CHECK_FALSE(maze::contact_same_node_exempt(false, true, false));
  CHECK(maze::contact_same_node_exempt(false, true, true));
  CHECK(contact_label_over_node(false) == kBlocked);
}

TEST_CASE("unexpanded subcells with magic-compat on do not block", OFF_REQ) {
  // Q-LEGACY-110 (proposed): Magic's plane mask of TT_SUBCELL reads past
  // its table; the capture build sees no plane (LEG-MZ-14).
  CHECK_FALSE(maze::subcell_blocks_route_types(true));
  MazeFixture f(route::maze::test::kM1Only, true);
  const maze::RouteRequest req = f.request();
  Engine e(req);
  e.init_route();
  e.paint_block({10, 10, 20, 20}, kSubcell, kHuge, kBlocked);
  CHECK(e.route_types()[f.rt(e, "metal1")].h.type_at({15, 15}) == kFree);
}

TEST_CASE("unexpanded subcells with magic-compat off block", OFF_REQ) {
  CHECK(maze::subcell_blocks_route_types(false));
  MazeFixture f(route::maze::test::kM1Only, false);
  const maze::RouteRequest req = f.request();
  Engine e(req);
  e.init_route();
  e.paint_block({10, 10, 20, 20}, kSubcell, kHuge, kBlocked);
  CHECK(e.route_types()[f.rt(e, "metal1")].h.type_at({15, 15}) == kBlocked);
}

TEST_CASE("endpoint expansion off with magic-compat on adds no start", OFF_REQ) {
  // Q-LEGACY-112 (proposed): Magic's marking adds no start term without
  // expansion, so the route fails.
  MazeFixture f(route::maze::test::kM1Only, true);
  f.style.expand_endpoints = false;
  f.paint({0, 0, 4, 4}, "metal1");
  f.paint({100, 0, 104, 4}, "metal1");
  const maze::RouteResult r = maze::route(f.route_request({0, 0}, {100, 0, 104, 4}, "metal1"));
  CHECK(r.code == maze::ResultCode::failure);
}

TEST_CASE("endpoint expansion off with magic-compat off starts under the point", OFF_REQ) {
  MazeFixture f(route::maze::test::kM1Only, false);
  f.style.expand_endpoints = false;
  f.paint({0, 0, 4, 4}, "metal1");
  f.paint({100, 0, 104, 4}, "metal1");
  const maze::RouteResult r = maze::route(f.route_request({0, 0}, {100, 0, 104, 4}, "metal1"));
  CHECK(r.code == maze::ResultCode::success);
}
