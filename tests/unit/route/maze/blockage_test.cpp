// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Derived quantities, blockage planes, lazy generation, registration,
// destination areas and initial paths (capability router-maze; m10-plot-route
// tasks.md 10.2, 10.4).
//
// Owner: MZ.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <utility>

#include "maze_fixture.hpp"

using namespace hefesto;
using namespace hefesto::route::maze::detail;
using route::maze::test::MazeFixture;

#define DERIVED_REQ "[cap:router-maze][req:Derived search quantities]"
#define BLOCK_REQ "[cap:router-maze][req:Blockage model]"
#define LAZY_REQ "[cap:router-maze][req:Lazy blockage generation]"
#define REG_REQ "[cap:router-maze][req:Start and destination registration]"
#define DEST_REQ "[cap:router-maze][req:Destination areas]"
#define INIT_REQ "[cap:router-maze][req:Initial paths]"

namespace {

constexpr db::Rect kHuge{-100000, -100000, 100000, 100000};

}  // namespace

TEST_CASE("bounds increment", DERIVED_REQ) {
  // metal1 (3, 3) and metal2 (3, 4): 30 * min(6, 7).
  const MazeFixture f;
  const auto req = f.request();
  Engine e(req);
  e.init_route();
  CHECK(e.bounds_increment() == 180);
  CHECK(e.max_walk_length() == 2 * e.context_radius());
}

TEST_CASE("contact bloat", DERIVED_REQ) {
  MazeFixture f;
  const tech::TileType m1 = f.type("metal1");
  f.style.contacts[0].route.width = 4;
  f.style.contacts[0].route.spacing[m1] = 2;
  for (route::RouteLayer& l : f.style.layers) {
    if (l.route.type == f.type("metal2")) {
      l.route.spacing[m1] = -1;
    }
  }
  const auto req = f.request();
  Engine e(req);
  e.init_route();
  const EngineType& c = e.route_types()[f.rt(e, "m2contact")];
  CHECK(c.bloat_bot[m1] == 5);
  CHECK(c.bloat_top[m1] == 3);
  CHECK(c.eff_width == 4);
}

// The bloat rows are computed with fixed-size, element-wise loops (the
// LEG-MZ-07 instruction gate); every column, the subcell one included,
// keeps mzComputeDerivedParms' values: (width + spacing - 1, spacing) per
// type, -1 without a rule, and a contact's largest over itself and its layers.
TEST_CASE("bloat rows cover every type column", DERIVED_REQ) {
  MazeFixture f;
  const tech::TileType m1 = f.type("metal1");
  const tech::TileType m2 = f.type("metal2");
  f.style.contacts[0].route.width = 4;
  f.style.contacts[0].route.spacing[m1] = 2;
  f.style.contacts[0].route.spacing[m2] = -1;
  f.style.contacts[0].route.subcell_spacing = 7;
  for (route::RouteLayer& l : f.style.layers) {
    l.route.spacing[m2] = -1;
  }
  const auto req = f.request();
  Engine e(req);
  e.init_route();
  const auto bloat = [](int width, int spacing) {
    return spacing >= 0 ? std::pair{width + spacing - 1, spacing} : std::pair{-1, -1};
  };
  for (const EngineType& t : e.route_types()) {
    for (std::size_t u = 0; u <= kSubcell; ++u) {
      INFO("type " << t.type << " column " << u);
      std::pair<int, int> want = bloat(t.width, t.spacing[u]);
      if (t.contact) {
        const EngineContact& c = e.contacts()[t.index];
        for (const std::size_t li : {c.layer1, c.layer2}) {
          const EngineType& l = e.route_types()[e.layers()[li].rt];
          const auto other = bloat(l.width, l.spacing[u]);
          want = {std::max(want.first, other.first), std::max(want.second, other.second)};
        }
      }
      CHECK(t.bloat_bot[u] == want.first);
      CHECK(t.bloat_top[u] == want.second);
    }
  }
  const EngineType& c = e.route_types()[f.rt(e, "m2contact")];
  CHECK(c.bloat_bot[m2] == -1);
  CHECK(c.bloat_top[kSubcell] == 7);
  CHECK(c.bloat_bot[kSubcell] == 10);
}

TEST_CASE("active order is reversed", DERIVED_REQ) {
  const MazeFixture f;  // m2 declared before m1
  const auto req = f.request();
  Engine e(req);
  e.init_route();
  REQUIRE(e.active_layers().size() == 2);
  CHECK(e.active_layers()[0] == f.layer(e, "metal1"));
  CHECK(e.active_layers()[1] == f.layer(e, "metal2"));
}

TEST_CASE("bloat of a metal obstacle", BLOCK_REQ) {
  MazeFixture f(route::maze::test::kM1Only);
  f.paint({10, 10, 20, 20}, "metal1");
  const auto req = f.request();
  Engine e(req);
  e.init_route();
  e.paint_block({10, 10, 20, 20}, f.type("metal1"), kHuge, kBlocked);
  const EngineType& t = e.route_types()[f.rt(e, "metal1")];
  CHECK(t.h.type_at({5, 5}) == kBlocked);
  CHECK(t.h.type_at({22, 22}) == kBlocked);
  CHECK(t.v.type_at({22, 5}) == kBlocked);
  CHECK(t.h.type_at({4, 10}) == kFree);
  CHECK(t.h.type_at({23, 10}) == kFree);
  CHECK(t.v.type_at({10, 23}) == kFree);
  CHECK(t.h.at({5, 5}).r == db::Rect{5, 5, 23, 23});
}

TEST_CASE("same-node shape", BLOCK_REQ) {
  MazeFixture f(route::maze::test::kM1Only);
  const auto req = f.request();
  Engine e(req);
  e.init_route();
  e.paint_block({10, 10, 20, 20}, f.type("metal1"), kHuge, kSameNode);
  const EngineType& t = e.route_types()[f.rt(e, "metal1")];
  CHECK(t.h.type_at({7, 10}) == kSameNode);
  CHECK(t.h.type_at({19, 16}) == kSameNode);
  CHECK(t.h.type_at({10, 7}) == kSameNode);
  CHECK(t.h.type_at({16, 19}) == kSameNode);
  CHECK(t.h.type_at({7, 7}) == kFree);    // corner prohibited
  CHECK(t.h.type_at({19, 19}) == kFree);  // corner prohibited
}

TEST_CASE("priority", BLOCK_REQ) {
  StripPlane p(false);
  p.paint({0, 0, 10, 10}, max_row(kLeftWalk));
  p.paint({0, 0, 10, 10}, max_row(kSameNode));
  CHECK(p.type_at({5, 5}) == kLeftWalk);
  p.paint({0, 0, 10, 10}, max_row(kBlocked));
  CHECK(p.type_at({5, 5}) == kBlocked);
}

TEST_CASE("a contact's own type is blocked, not same-node, over its node", BLOCK_REQ) {
  // Q-LEGACY-88 (replicate): mzPaintBlockType paints the full bloated
  // block, with the blocked label, for a contact painted as same-node into
  // its own route type.
  MazeFixture f;
  const auto req = f.request();
  Engine e(req);
  e.init_route();
  e.paint_block({10, 10, 20, 20}, f.type("m2contact"), kHuge, kSameNode);
  const EngineType& c = e.route_types()[f.rt(e, "m2contact")];
  CHECK(c.h.type_at({15, 15}) == kBlocked);
  CHECK(e.route_types()[f.rt(e, "metal1")].h.type_at({15, 12}) == kSameNode);
}

TEST_CASE("first generation window", LAZY_REQ) {
  const MazeFixture f;
  const auto req = f.request();
  Engine e(req);
  e.init_route();
  e.extend_bounds(db::Point{0, 0});
  const StripTile b = e.h_bounds().at({0, 0});
  CHECK(b.type == kInBounds);
  CHECK(b.r == db::Rect{-360, -360, 360, 360});
  CHECK(e.h_bounds().type_at({360, 0}) == kFree);
  CHECK(e.v_bounds().at({0, 0}).r == db::Rect{-360, -360, 360, 360});
}

TEST_CASE("unexpanded destination", REG_REQ) {
  MazeFixture f;
  f.style.expand_endpoints = false;
  const auto req = f.request();
  Engine e(req);
  e.init_route();
  e.add_dest({0, 0, 4, 4}, f.type("m2contact"));
  CHECK(e.dest_plane(f.layer(e, "metal1")).type_at({1, 1}) == f.type("metal1"));
  CHECK(e.dest_plane(f.layer(e, "metal2")).type_at({1, 1}) == f.type("metal2"));
  CHECK(e.dest_plane(f.layer(e, "metal1")).type_at({5, 1}) == tech::kSpace);
}

TEST_CASE("expanded endpoints collect the connected start tiles", REG_REQ) {
  MazeFixture f;
  f.paint({0, 0, 10, 4}, "metal1");
  f.paint({10, 0, 14, 20}, "metal1");
  const auto req = f.request();
  Engine e(req);
  e.init_route();
  e.add_start({0, 0}, f.type("metal1"));
  CHECK_FALSE(e.start_terms().empty());
  bool reached = false;
  for (const Term& t : e.start_terms()) {
    reached = reached || t.rect.y1 == 20;
  }
  CHECK(reached);
}

TEST_CASE("destination labels", DEST_REQ) {
  MazeFixture f(route::maze::test::kM1Only);
  f.paint({10, 10, 20, 20}, "metal1");
  const auto req = f.request();
  Engine e(req);
  e.init_route();
  e.add_dest({10, 10, 20, 20}, f.type("metal1"));
  EngineTestAccess::build_dest_area_blocks(e);
  const EngineType& t = e.route_types()[f.rt(e, "metal1")];
  CHECK(t.h.type_at({10, 7}) == kDestArea);
  CHECK(t.h.type_at({16, 19}) == kDestArea);
  CHECK(t.h.type_at({7, 10}) == kDestArea);
  CHECK(t.h.type_at({19, 16}) == kDestArea);
  CHECK(t.h.type_at({18, 18}) != kDestArea);
  bool has7 = false;
  bool has20 = false;
  for (std::size_t i = 0; i < e.x_align().size(); ++i) {
    has7 = has7 || e.x_align().at(i) == 7;
    has20 = has20 || e.x_align().at(i) == 20;
  }
  CHECK(has7);
  CHECK(has20);
}

TEST_CASE("walk length cap", DEST_REQ) {
  MazeFixture f(route::maze::test::kM1Only);
  f.style.max_walk_length = 12;
  const auto req = f.request();
  Engine e(req);
  e.init_route();
  EngineType& t = EngineTestAccess::type(e, f.rt(e, "metal1"));
  t.h.paint({-40, 10, 7, 17}, max_row(kSameNode));
  t.h.paint({7, 10, 17, 17}, max_row(kDestArea));
  std::vector<Walk> walks;
  EngineTestAccess::h_walks(e, f.rt(e, "metal1"), t.h.at({8, 12}), walks);
  REQUIRE(walks.size() == 1);
  CHECK(walks[0].label == kLeftWalk);
  CHECK(walks[0].rect == db::Rect{-5, 10, 7, 17});
}

TEST_CASE("regression: contact walks over a destination are painted on the other layer", DEST_REQ) {
  // Q-LEGACY-111 (fix, both modes): Magic's mzCWalksFunc2 crashes on the
  // first contact walk; the decided fix paints the walks rather than
  // building none. A metal1 destination larger than m2c gets contact-walk
  // labels on metal2 over it.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    MazeFixture f(route::maze::test::kM1M2, compat);
    f.paint({10, 10, 60, 60}, "metal1");
    const auto req = f.request();
    Engine e(req);
    e.init_route();
    e.add_dest({10, 10, 60, 60}, f.type("metal1"));
    EngineTestAccess::build_dest_area_blocks(e);
    tech::TypeMask walk_labels;
    walk_labels.set(kAboveLrWalk);
    walk_labels.set(kAboveUdWalk);
    walk_labels.set(kBelowLrWalk);
    walk_labels.set(kBelowUdWalk);
    const auto count = [&](const StripPlane& plane) {
      int n = 0;
      plane.enumerate({10, 10, 60, 60}, walk_labels, [&](const StripTile&) {
        ++n;
        return true;
      });
      return n;
    };
    const EngineType& m2 = e.route_types()[f.rt(e, "metal2")];
    CHECK(count(m2.h) > 0);
    CHECK(count(m2.v) > 0);
    const EngineType& m1 = e.route_types()[f.rt(e, "metal1")];
    CHECK(count(m1.h) == 0);  // the walks belong to the contact's other layer
  }
}

TEST_CASE("start on route layer", INIT_REQ) {
  MazeFixture f;
  f.paint({10, 10, 20, 20}, "metal1");
  f.paint({200, 10, 210, 20}, "metal1");
  const auto req = f.route_request({10, 10}, {200, 10, 210, 20}, "metal1");
  Engine e(req);
  e.init_route();
  e.add_dest({200, 10, 210, 20}, f.type("metal1"));
  e.add_start({10, 10}, f.type("metal1"));
  REQUIRE(e.prepare_search());
  // The first start-type tile in srect (9,9)-(20,20) of metal1's h-plane.
  db::Point expected{};
  bool found = false;
  tech::TypeMask starts;
  for (tech::TileType l = kSameNode; l <= kDestArea; ++l) {
    starts.set(l);
  }
  e.route_types()[f.rt(e, "metal1")].h.enumerate({9, 9, 20, 20}, starts, [&](const StripTile& t) {
    expected = {t.r.x0, t.r.y0};
    found = true;
    return false;
  });
  REQUIRE(found);
  bool initial = false;
  for (const Path& p : e.paths()) {
    if (p.back == kNoPath && p.layer == f.layer(e, "metal1") && p.point == expected && p.orient == 'O' &&
        p.extend == (kEcAllDirections | kEcUdContacts | kEcLrContacts)) {
      initial = true;
    }
  }
  CHECK(initial);
  CHECK(e.min_initial_cost() < kCostMax);
}
