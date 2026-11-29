// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Path records, the cost model, interesting points, contact and walk
// extension, the windowed bloom search and the heaps (capability
// router-maze; m10-plot-route tasks.md 10.4-10.6).
//
// Owner: MZ.

#include <catch2/catch_test_macros.hpp>

#include "maze_fixture.hpp"

using namespace hefesto;
using namespace hefesto::route::maze::detail;
using route::maze::test::MazeFixture;

#define RECORD_REQ "[cap:router-maze][req:Path records and the hashed-best rule]"
#define SEGMENT_REQ "[cap:router-maze][req:Segment cost model]"
#define HINT_REQ "[cap:router-maze][req:Hint, fence and rotate layers]"
#define POINTS_REQ "[cap:router-maze][req:Interesting points]"
#define CONTACT_REQ "[cap:router-maze][req:Contact extension]"
#define WALK_REQ "[cap:router-maze][req:Walk extension]"
#define SEARCH_REQ "[cap:router-maze][req:Windowed bloom search]"
#define HEAP_REQ "[cap:router-maze][req:Heap ordering]"

namespace {

// An engine after MZInitRoute with an estimate plane (no destination: every
// estimate is COST_MAX), ready for single steps.
struct Stepper {
  MazeFixture f;
  route::maze::RouteRequest req;
  std::unique_ptr<Engine> e;

  explicit Stepper(std::string_view mzrouter = route::maze::test::kM1M2) : f(mzrouter) {}

  Engine& start() {
    req = f.request();
    e = std::make_unique<Engine>(req);
    e->init_route();
    EngineTestAccess::build_estimate(*e);
    return *e;
  }
};

}  // namespace

TEST_CASE("hash rejection on equal cost", RECORD_REQ) {
  Stepper s;
  Engine& e = s.start();
  const std::size_t m1 = s.f.layer(e, "metal1");
  EngineTestAccess::add_point(e, kNoPath, {50, 10}, m1, 'H', kEcComplete, 900, Source::init);
  const std::size_t before = e.paths().size();
  EngineTestAccess::add_point(e, kNoPath, {50, 10}, m1, 'H', kEcComplete, 900, Source::init);
  CHECK(e.paths().size() == before);
  EngineTestAccess::add_point(e, kNoPath, {50, 10}, m1, 'H', kEcComplete, 899, Source::init);
  CHECK(e.paths().size() == before + 1);
}

TEST_CASE("jog cost", RECORD_REQ) {
  // m1: hCost 64, vCost 32, jogCost 256; the parent arrives horizontally
  // with E = 1000 and T = 400; a complete point (T = 0) 5 units up.
  Stepper s;
  Engine& e = s.start();
  const std::size_t m1 = s.f.layer(e, "metal1");
  const PathId parent = e.add_raw_path(Path{{0, 0}, static_cast<std::uint32_t>(m1), 'H', kEcAll, 1000, 400, kNoPath});
  EngineTestAccess::add_point(e, parent, {0, 5}, m1, 'V', kEcComplete, 5 * 32, Source::bloom);
  CHECK(e.paths().back().cost == 5 * 32 + 256 + 1000 - 400 + 0);
  // No jog after a contact.
  const PathId contact = e.add_raw_path(Path{{9, 0}, static_cast<std::uint32_t>(m1), 'O', kEcAll, 1000, 400, kNoPath});
  EngineTestAccess::add_point(e, contact, {9, 5}, m1, 'V', kEcComplete, 5 * 32, Source::bloom);
  CHECK(e.paths().back().cost == 5 * 32 + 1000 - 400);
}

TEST_CASE("rotate swaps costs", SEGMENT_REQ HINT_REQ) {
  // m2: hCost 32, vCost 64; a horizontal walk of length 10 inside rotate.
  Stepper s;
  Engine& e = s.start();
  const std::size_t m2 = s.f.layer(e, "metal2");
  EngineType& t = EngineTestAccess::type(e, e.layers()[m2].rt);
  t.h.paint({-5, 10, 5, 17}, max_row(kLeftWalk));
  EngineTestAccess::v_rotate(e).paint({-100, -100, 100, 100}, max_row(kHint));
  const PathId p = e.add_raw_path(Path{{-5, 12}, static_cast<std::uint32_t>(m2), 'H', kEcWalkRight, 0, 0, kNoPath});
  EngineTestAccess::set_source(e, Source::walk);
  EngineTestAccess::walk_straight(e, p, kEcWalkRight);
  CHECK(e.paths().back().point == db::Point{5, 12});
  CHECK(e.paths().back().cost == 640);
}

TEST_CASE("hint cost", SEGMENT_REQ HINT_REQ) {
  Stepper s;
  Engine& e = s.start();
  EngineTestAccess::v_hint(e).paint({-5, 25, 30, 40}, max_row(kHint));
  CHECK(EngineTestAccess::hint_cost(e, s.f.layer(e, "metal1"), {0, 10}, 20, true) == 20 * 1 * 15);
  CHECK(EngineTestAccess::hint_cost(e, s.f.layer(e, "metal1"), {0, 30}, 20, true) == 0);  // inside magnet
}

TEST_CASE("walk into destination", WALK_REQ) {
  Stepper s;
  Engine& e = s.start();
  const std::size_t m1 = s.f.layer(e, "metal1");
  EngineType& t = EngineTestAccess::type(e, e.layers()[m1].rt);
  t.h.paint({-5, 10, 7, 17}, max_row(kLeftWalk));
  const PathId p = e.add_raw_path(Path{{-3, 12}, static_cast<std::uint32_t>(m1), 'H', kEcWalkRight, 0, 0, kNoPath});
  EngineTestAccess::set_source(e, Source::walk);
  EngineTestAccess::walk_straight(e, p, kEcWalkRight);
  const Path& done = e.paths().back();
  CHECK(done.point == db::Point{7, 12});
  CHECK(done.extend == kEcComplete);
  CHECK(done.cost == 10 * 64);
}

TEST_CASE("stop before obstacle", POINTS_REQ) {
  Stepper s(route::maze::test::kM1Only);
  Engine& e = s.start();
  const std::size_t m1 = s.f.layer(e, "metal1");
  e.extend_bounds(db::Point{0, 0});
  EngineType& t = EngineTestAccess::type(e, e.layers()[m1].rt);
  t.h.paint({12, -100, 20, 100}, max_row(kBlocked));
  t.v.paint({12, -100, 20, 100}, max_row(kBlocked));
  const PathId p = e.add_raw_path(Path{{0, 0}, static_cast<std::uint32_t>(m1), 'O', kEcRight, 0, 0, kNoPath});
  EngineTestAccess::set_source(e, Source::bloom);
  const std::size_t before = e.paths().size();
  e.extend_path(p);
  REQUIRE(e.paths().size() == before + 1);
  CHECK(e.paths().back().point == db::Point{11, 0});
  CHECK(e.paths().back().extend == (kEcRight | kEcUp | kEcDown));
}

TEST_CASE("ties merge reasons", POINTS_REQ) {
  Stepper s(route::maze::test::kM1Only);
  Engine& e = s.start();
  const std::size_t m1 = s.f.layer(e, "metal1");
  e.extend_bounds(db::Point{0, 0});
  EngineType& t = EngineTestAccess::type(e, e.layers()[m1].rt);
  t.h.paint({21, -100, 30, 100}, max_row(kBlocked));
  t.v.paint({21, -100, 30, 100}, max_row(kBlocked));
  EngineTestAccess::x_align(e).insert(20);
  const PathId p = e.add_raw_path(Path{{0, 0}, static_cast<std::uint32_t>(m1), 'O', kEcRight, 0, 0, kNoPath});
  EngineTestAccess::set_source(e, Source::bloom);
  e.extend_path(p);
  CHECK(e.paths().back().point == db::Point{20, 0});
  CHECK(e.paths().back().extend == (kEcRight | kEcUp | kEcDown | kEcUdContacts | kEcLrContacts));
}

TEST_CASE("contact too close to previous contact", CONTACT_REQ) {
  Stepper s;
  const tech::TileType m2c = s.f.type("m2contact");
  s.f.style.contacts[0].route.width = 4;
  s.f.style.contacts[0].route.length = 4;
  s.f.style.contacts[0].route.spacing[m2c] = 2;
  Engine& e = s.start();
  const auto m1 = static_cast<std::uint32_t>(s.f.layer(e, "metal1"));
  const auto m2 = static_cast<std::uint32_t>(s.f.layer(e, "metal2"));
  const PathId p0 = e.add_raw_path(Path{{10, 10}, m1, 'O', kEcAll, 0, 0, kNoPath});
  const PathId p1 = e.add_raw_path(Path{{10, 10}, m2, 'O', kEcAll, 0, 0, p0});
  const PathId near = e.add_raw_path(Path{{14, 10}, m2, 'H', kEcAll, 0, 0, p1});
  EngineTestAccess::set_source(e, Source::bloom);
  const std::size_t before = e.paths().size();
  EngineTestAccess::extend_via_contacts(e, near, true);
  CHECK(e.paths().size() == before);
  const PathId far = e.add_raw_path(Path{{16, 10}, m2, 'H', kEcAll, 0, 0, p1});
  EngineTestAccess::extend_via_contacts(e, far, true);
  CHECK(e.paths().size() == before + 2);  // the far point, and its contact
  CHECK(e.paths().back().orient == 'O');
  CHECK(e.paths().back().layer == m1);
}

TEST_CASE("window sweep termination", SEARCH_REQ) {
  Stepper s;
  Engine& e = s.start();
  EngineTestAccess::set_initial(e, 1000);
  EngineTestAccess::blooms(e) = 22;
  EngineTestAccess::complete(e).add(5, 0);
  CHECK_FALSE(EngineTestAccess::select_bloom(e));
  CHECK(EngineTestAccess::result(e).stats.end_reason == route::maze::EndReason::complete);
}

TEST_CASE("adjusted-cost comparison", SEARCH_REQ) {
  // penalty 1024.0 (m 2048, e 1); window max 900 (initial 900 + 10000
  // - 500 * 20 blooms).
  Stepper s;
  Engine& e = s.start();
  EngineTestAccess::set_initial(e, 900);
  EngineTestAccess::blooms(e) = 20;
  const auto m1 = static_cast<std::uint32_t>(s.f.layer(e, "metal1"));
  const PathId in_window = e.add_raw_path(Path{{0, 0}, m1, 'H', kEcAll, 5000, 100, kNoPath});
  const PathId outside = e.add_raw_path(Path{{1, 0}, m1, 'H', kEcAll, 3000, 901, kNoPath});
  EngineTestAccess::min_cost(e).add(5000, in_window);
  EngineTestAccess::min_adj(e).add(3000 + 901 * 1024, outside);
  REQUIRE(EngineTestAccess::select_bloom(e));
  REQUIRE(EngineTestAccess::bloom(e).size() == 1);
  CHECK(EngineTestAccess::bloom(e).back() == outside);  // 3000 + 1024 = 4024 < 5000
}

TEST_CASE("straight stack continuation", SEARCH_REQ) {
  Stepper s;
  Engine& e = s.start();
  const auto m1 = static_cast<std::uint32_t>(s.f.layer(e, "metal1"));
  const PathId bloom = e.add_raw_path(Path{{0, 0}, m1, 'H', kEcAll, 1000, 0, kNoPath});
  EngineTestAccess::set_window(e, 0, 0, 1000 + 1);  // bloom from E = 1000, bloomDeltaCost 1
  const PathId same = e.add_raw_path(Path{{5, 0}, m1, 'H', kEcAll, 1000, 0, bloom});
  EngineTestAccess::dispatch(e, same, bloom, Source::straight);
  CHECK(EngineTestAccess::straight(e).back() == same);
  const PathId dearer = e.add_raw_path(Path{{6, 0}, m1, 'H', kEcAll, 1001, 0, bloom});
  EngineTestAccess::dispatch(e, dearer, bloom, Source::straight);
  CHECK(EngineTestAccess::downhill(e).back() == dearer);
}

TEST_CASE("equal keys before first removal", HEAP_REQ) {
  MagicHeap h(false);
  h.add(5, 'a');
  h.add(3, 'b');
  h.add(5, 'c');
  CHECK(h.remove_top()->id == 'b');
  CHECK(h.remove_top()->id == 'c');
  CHECK(h.remove_top()->id == 'a');
  CHECK_FALSE(h.remove_top());
}

TEST_CASE("equal keys after build", HEAP_REQ) {
  MagicHeap h(false);
  h.add(4, 'x');
  REQUIRE(h.top());
  h.add(4, 'y');
  CHECK(h.remove_top()->id == 'x');
  CHECK(h.remove_top()->id == 'y');
}

TEST_CASE("max heap keeps the biggest on top", HEAP_REQ) {
  MagicHeap h(true);
  for (const std::int64_t k : {3, 9, 1, 9, 4}) {
    h.add(k, static_cast<std::uint32_t>(h.size()));
  }
  CHECK(h.remove_top()->key == 9);
  CHECK(h.remove_top()->key == 9);
  CHECK(h.remove_top()->key == 4);
}
