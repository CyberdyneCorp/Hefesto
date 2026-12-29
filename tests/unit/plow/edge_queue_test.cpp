// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// plow::EdgeQueue (capability plow, "Edge queue ordering and merging";
// m12-plowing tasks.md 5.4): the clamp, cell edges by use, paint edges split
// by maximum and merged, leftmost and rightmost pops with the plane tie rule.
// Owner: PLANE.

#include <catch2/catch_test_macros.hpp>

#include <vector>

#include "hefesto/plow/queue/edge_queue.hpp"

namespace plow = hefesto::plow;
using plow::Edge;
using plow::EdgeQueue;

#define QUEUE_TAGS "[cap:plow][req:Edge queue ordering and merging]"

namespace {

constexpr hefesto::tech::PlaneId kM1 = 7;
constexpr hefesto::tech::PlaneId kM2 = 8;
constexpr hefesto::tech::TileType kMetal1 = 20;
constexpr hefesto::tech::TileType kPoly = 21;

Edge paint(hefesto::db::Coord x, hefesto::db::Coord ybot, hefesto::db::Coord ytop, hefesto::db::Coord newx,
           hefesto::tech::PlaneId plane = kM1, hefesto::tech::TileType rtype = kMetal1) {
  Edge e;
  e.x = x;
  e.newx = newx;
  e.ybot = ybot;
  e.ytop = ytop;
  e.plane = plane;
  e.ltype = hefesto::tech::kSpace;
  e.rtype = rtype;
  return e;
}

struct Span {
  hefesto::db::Coord ybot;
  hefesto::db::Coord ytop;
  hefesto::db::Coord newx;
  friend bool operator==(const Span&, const Span&) = default;
};

std::vector<Span> spans(const EdgeQueue& q, hefesto::tech::PlaneId plane, hefesto::db::Coord x) {
  std::vector<Span> out;
  for (const Edge& e : q.bin(plane, x)) {
    out.push_back(Span{e.ybot, e.ytop, e.newx});
  }
  return out;
}

}  // namespace

TEST_CASE("Overlapping queued edges split by maximum", QUEUE_TAGS) {
  EdgeQueue q(100);
  q.add(paint(10, 0, 10, 15));
  q.add(paint(10, 5, 20, 18));
  CHECK(spans(q, kM1, 10) == std::vector<Span>{{0, 5, 15}, {5, 20, 18}});
  CHECK(q.size() == 2);
}

TEST_CASE("Already moved edge skipped", QUEUE_TAGS) {
  // The same edge queued with newx 20 then 18 is one edge to x = 20.
  EdgeQueue q(100);
  q.add(paint(10, 0, 10, 20));
  q.add(paint(10, 0, 10, 18));
  REQUIRE(q.size() == 1);
  const auto e = q.pop_leftmost();
  REQUIRE(e);
  CHECK(e->newx == 20);
  CHECK(q.empty());
}

TEST_CASE("queued edges are clamped to the plow distance", QUEUE_TAGS) {
  EdgeQueue q(16);
  CHECK(q.add(paint(10, 0, 10, 40)));
  CHECK_FALSE(q.add(paint(30, 0, 10, 46)));
  CHECK(q.bin(kM1, 10).front().newx == 26);
  CHECK(q.clamped() == 1);
  // A crafted distance cannot overflow the clamp (Q-LEGACY-56).
  EdgeQueue huge(hefesto::db::kInfinity);
  CHECK_FALSE(huge.add(paint(hefesto::db::kInfinity - 1, 0, 1, hefesto::db::kInfinity)));
}

TEST_CASE("touching edges with the same final position merge", QUEUE_TAGS) {
  EdgeQueue q(100);
  q.add(paint(10, 0, 5, 15));
  q.add(paint(10, 10, 20, 15));
  q.add(paint(10, 5, 10, 15));  // fills the gap: one edge 0..20
  CHECK(spans(q, kM1, 10) == std::vector<Span>{{0, 20, 15}});
  CHECK(q.size() == 1);
}

TEST_CASE("an added edge inside a longer one splits it in three", QUEUE_TAGS) {
  EdgeQueue q(100);
  q.add(paint(10, 0, 30, 15));
  q.add(paint(10, 10, 20, 18));
  CHECK(spans(q, kM1, 10) == std::vector<Span>{{0, 10, 15}, {10, 20, 18}, {20, 30, 15}});
  q.add(paint(10, 10, 20, 12));  // smaller: nothing changes
  CHECK(spans(q, kM1, 10) == std::vector<Span>{{0, 10, 15}, {10, 20, 18}, {20, 30, 15}});
  CHECK(q.size() == 3);
}

TEST_CASE("edges of other types keep their own pieces", QUEUE_TAGS) {
  EdgeQueue q(100);
  q.add(paint(10, 0, 10, 15));
  q.add(paint(10, 10, 20, 15, kM1, kPoly));
  CHECK(spans(q, kM1, 10) == std::vector<Span>{{0, 10, 15}, {10, 20, 15}});
}

TEST_CASE("cell edges keep one edge per use", QUEUE_TAGS) {
  EdgeQueue q(100);
  Edge a = paint(20, 0, 10, 24, plow::kCellPlane, 0);
  a.use = 0;
  Edge b = a;
  b.use = 1;
  q.add(a);
  q.add(b);
  a.newx = 30;
  q.add(a);
  const auto bin = q.bin(plow::kCellPlane, 20);
  REQUIRE(bin.size() == 2);
  CHECK(bin[0].use == 1u);  // prepended
  CHECK(bin[1].use == 0u);
  CHECK(bin[1].newx == 30);
}

TEST_CASE("leftmost and rightmost pops with the plane tie rule", QUEUE_TAGS) {
  EdgeQueue q(100);
  q.add(paint(10, 0, 10, 15, kM2));
  q.add(paint(10, 20, 30, 15, kM1));
  q.add(paint(30, 0, 10, 35, kM2));
  Edge cell = paint(10, 0, 10, 12, plow::kCellPlane, 0);
  cell.use = 3;
  q.add(cell);
  // Ties at x = 10: the cell plane, then the lowest paint plane.
  CHECK(q.pop_leftmost()->plane == plow::kCellPlane);
  CHECK(q.pop_leftmost()->plane == kM1);
  CHECK(q.pop_rightmost()->x == 30);
  const auto last = q.pop_rightmost();
  REQUIRE(last);
  CHECK(last->plane == kM2);
  CHECK_FALSE(q.pop_leftmost());
  CHECK(q.empty());
}
