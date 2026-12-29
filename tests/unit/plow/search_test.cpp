// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The plowing search primitives (capability plow, "Shadow search and
// atomize primitives", "Outline tracing primitive", "Real width";
// m12-plowing tasks.md 6.1-6.3): forward, initial and backward shadow
// searches, atomizing, outline tracing in each heading, and the width
// search.
// Owner: ENGINE.

#include <catch2/catch_test_macros.hpp>

#include <vector>

#include "hefesto/plow/rules/search.hpp"
#include "hefesto/plow/rules/width.hpp"
#include "scene_fixture.hpp"

namespace db = hefesto::db;
namespace plow = hefesto::plow;
namespace tech = hefesto::tech;
using db::Rect;
using plow::Edge;
using plow::Heading;
using plow::OutlineSegment;
using plow::test::Scene;

#define SHADOW_TAGS "[cap:plow][req:Shadow search and atomize primitives]"
#define OUTLINE_TAGS "[cap:plow][req:Outline tracing primitive]"
#define WIDTH_TAGS "[cap:plow][req:Real width]"

namespace {

std::vector<Edge> run_shadow(Scene& s, const Rect& area, const tech::TypeMask& ok, int which = 0) {
  std::vector<Edge> out;
  const auto visit = [&](const Edge& e) {
    out.push_back(e);
    return false;
  };
  const tech::PlaneId m1 = s.t.plane("metal1");
  if (which == 0) {
    (void)plow::shadow(*s.planes, m1, area, ok, visit);
  } else if (which == 1) {
    (void)plow::shadow_initial(*s.planes, m1, area, ok, visit);
  } else {
    (void)plow::shadow_back(*s.planes, m1, area, ok, visit);
  }
  return out;
}

std::vector<OutlineSegment> trace(Scene& s, db::Point start, const tech::TypeMask& inside, Heading initial,
                                  std::size_t count) {
  std::vector<OutlineSegment> out;
  plow::trace_outline(*s.planes, s.t.plane("metal1"), start, inside, initial, plow::kAllHeadings,
                      [&](const OutlineSegment& seg) {
                        out.push_back(seg);
                        return out.size() >= count;
                      });
  return out;
}

const tech::TypeMask kSpaceOnly = tech::TypeMask::of(tech::kSpace);

}  // namespace

TEST_CASE("Shadow stops at the first opaque edge", SHADOW_TAGS) {
  Scene s({}, {}, {{"metal1", Rect{10, 0, 13, 10}}, {"metal1", Rect{20, 0, 23, 10}}});
  const auto edges = run_shadow(s, Rect{5, 0, 30, 10}, kSpaceOnly);
  REQUIRE(edges.size() == 1);
  CHECK(edges[0].x == 10);
  CHECK(edges[0].ybot == 0);
  CHECK(edges[0].ytop == 10);
  CHECK(edges[0].ltype == tech::kSpace);
  CHECK(edges[0].rtype == s.t.type("metal1"));
  CHECK(edges[0].newx == 10);
}

TEST_CASE("Shadow sees only edges right of the area's left side", SHADOW_TAGS) {
  // The search starts in the metal1 at x = 10, so its own left edge is not
  // seen; the walk crosses the transparent space to the next wire.
  Scene s({}, {}, {{"metal1", Rect{10, 0, 13, 10}}, {"metal1", Rect{20, 0, 23, 10}}});
  const auto edges = run_shadow(s, Rect{10, 0, 30, 10}, kSpaceOnly);
  REQUIRE(edges.size() == 1);
  CHECK(edges[0].x == 20);
  CHECK(run_shadow(s, Rect{10, 0, 20, 10}, kSpaceOnly).empty());  // x = area.x1 is not seen
}

TEST_CASE("Shadow reports top to bottom, one edge per y", SHADOW_TAGS) {
  Scene s({}, {}, {{"metal1", Rect{10, 0, 13, 5}}, {"metal1", Rect{15, 5, 18, 10}}, {"metal1", Rect{25, 0, 28, 10}}});
  const auto edges = run_shadow(s, Rect{0, 0, 30, 10}, kSpaceOnly);
  REQUIRE(edges.size() == 2);
  CHECK((edges[0].x == 15 && edges[0].ybot == 5 && edges[0].ytop == 10));
  CHECK((edges[1].x == 10 && edges[1].ybot == 0 && edges[1].ytop == 5));
}

TEST_CASE("Shadow reports the final position of the right-hand tile", SHADOW_TAGS) {
  Scene s({}, {}, {{"metal1", Rect{10, 0, 13, 10}}});
  s.planes->move_edge(s.edge("metal1", 13, 0, 10, 16, "metal1", "space"));
  s.planes->move_edge(s.edge("metal1", 10, 0, 10, 14, "space", "metal1"));
  const auto edges = run_shadow(s, Rect{0, 0, 30, 10}, kSpaceOnly);
  REQUIRE(edges.size() == 1);
  CHECK(edges[0].x == 10);
  CHECK(edges[0].newx == 14);
}

TEST_CASE("Shadow stops when the visitor asks", SHADOW_TAGS) {
  Scene s({}, {}, {{"metal1", Rect{10, 0, 13, 5}}, {"metal1", Rect{15, 5, 18, 10}}});
  int seen = 0;
  const bool stopped = plow::shadow(*s.planes, s.t.plane("metal1"), Rect{0, 0, 30, 10}, kSpaceOnly, [&](const Edge&) {
    ++seen;
    return true;
  });
  CHECK(stopped);
  CHECK(seen == 1);
}

TEST_CASE("Initial shadow reports type changes with an opaque side", SHADOW_TAGS) {
  // Only m2c is opaque: space | metal1 (both transparent) is crossed and
  // metal1 | m2c reported.
  Scene s({}, {}, {{"metal1", Rect{10, 0, 15, 10}}, {"m2c", Rect{15, 0, 20, 10}}});
  const tech::TypeMask ok = kSpaceOnly | s.t.mask({"metal1"});
  auto edges = run_shadow(s, Rect{5, 0, 30, 10}, ok, 1);
  REQUIRE(edges.size() == 1);
  CHECK(edges[0].x == 15);
  CHECK(edges[0].ltype == s.t.type("metal1"));
  CHECK(edges[0].rtype == s.t.type("m2c"));
  // Every type opaque (the default layers of a box plow): the first change.
  edges = run_shadow(s, Rect{5, 0, 30, 10}, tech::TypeMask{}, 1);
  REQUIRE(edges.size() == 1);
  CHECK(edges[0].x == 10);
}

TEST_CASE("Backward shadow mirrors the forward one", SHADOW_TAGS) {
  Scene s({}, {}, {{"metal1", Rect{10, 0, 13, 10}}, {"metal1", Rect{20, 0, 23, 10}}});
  const auto edges = run_shadow(s, Rect{5, 0, 30, 10}, kSpaceOnly, 2);
  REQUIRE(edges.size() == 1);
  CHECK(edges[0].x == 23);
  CHECK(edges[0].ltype == s.t.type("metal1"));
  CHECK(edges[0].rtype == tech::kSpace);
  CHECK(edges[0].newx == 23);
}

TEST_CASE("Atomize reports one edge per left neighbour", SHADOW_TAGS) {
  Scene s({}, {}, {{"m2c", Rect{5, 0, 10, 5}}, {"metal1", Rect{10, 0, 13, 10}}});
  std::vector<Edge> edges;
  (void)plow::atomize(*s.planes, s.t.plane("metal1"), Rect{10, 0, 20, 10}, [&](const Edge& e) {
    edges.push_back(e);
    return false;
  });
  REQUIRE(edges.size() == 2);
  CHECK((edges[0].ltype == s.t.type("m2c") && edges[0].ybot == 0 && edges[0].ytop == 5 && edges[0].newx == 20));
  CHECK((edges[1].ltype == tech::kSpace && edges[1].ybot == 5 && edges[1].ytop == 10 && edges[1].newx == 20));
  CHECK(edges[1].rtype == s.t.type("metal1"));
}

TEST_CASE("Atomize skips tiles already moved far enough", SHADOW_TAGS) {
  Scene s({}, {}, {{"metal1", Rect{10, 0, 13, 10}}});
  s.planes->move_edge(s.edge("metal1", 13, 0, 10, 30, "metal1", "space"));
  s.planes->move_edge(s.edge("metal1", 10, 0, 10, 25, "space", "metal1"));
  int seen = 0;
  (void)plow::atomize(*s.planes, s.t.plane("metal1"), Rect{10, 0, 20, 10}, [&](const Edge&) {
    ++seen;
    return false;
  });
  CHECK(seen == 0);
}

TEST_CASE("Turn west at the top of a wire", OUTLINE_TAGS) {
  Scene s({}, {}, {{"metal1", Rect{0, 0, 3, 10}}});
  const auto segs = trace(s, db::Point{3, 10}, s.t.mask({"metal1"}), Heading::north, 1);
  REQUIRE(segs.size() == 1);
  CHECK(segs[0].current == Heading::west);
  CHECK(segs[0].prev == Heading::north);
  CHECK(segs[0].rect == Rect{0, 10, 3, 10});
}

TEST_CASE("Outline heading north goes round counter-clockwise", OUTLINE_TAGS) {
  Scene s({}, {}, {{"metal1", Rect{0, 0, 3, 10}}});
  const auto segs = trace(s, db::Point{3, 0}, s.t.mask({"metal1"}), Heading::north, 5);
  REQUIRE(segs.size() == 4);  // the fifth would be the first again
  CHECK((segs[0].current == Heading::north && segs[0].rect == Rect{3, 0, 3, 10}));
  CHECK(segs[0].next == Heading::west);
  CHECK((segs[1].current == Heading::west && segs[1].rect == Rect{0, 10, 3, 10}));
  CHECK((segs[2].current == Heading::south && segs[2].rect == Rect{0, 0, 0, 10}));
  CHECK((segs[3].current == Heading::east && segs[3].rect == Rect{0, 0, 3, 0}));
  CHECK(segs[3].next == Heading::north);
}

TEST_CASE("Outline heading north turns east under an overhang", OUTLINE_TAGS) {
  Scene s({}, {}, {{"metal1", Rect{0, 0, 3, 10}}, {"metal1", Rect{0, 10, 8, 15}}});
  const auto segs = trace(s, db::Point{3, 10}, s.t.mask({"metal1"}), Heading::north, 1);
  REQUIRE(segs.size() == 1);
  CHECK(segs[0].current == Heading::east);
  CHECK(segs[0].rect == Rect{3, 10, 8, 10});
}

TEST_CASE("Outline heading south goes straight down a left side", OUTLINE_TAGS) {
  Scene s({}, {}, {{"metal1", Rect{0, 0, 3, 10}}});
  const auto segs = trace(s, db::Point{0, 10}, s.t.mask({"metal1"}), Heading::south, 2);
  REQUIRE(segs.size() == 2);
  CHECK((segs[0].current == Heading::south && segs[0].rect == Rect{0, 0, 0, 10}));
  CHECK((segs[1].current == Heading::east && segs[1].rect == Rect{0, 0, 3, 0}));
}

TEST_CASE("Outline heading south turns west on top of material", OUTLINE_TAGS) {
  Scene s({}, {}, {{"metal1", Rect{0, 0, 10, 10}}});
  const auto segs = trace(s, db::Point{3, 10}, s.t.mask({"metal1"}), Heading::south, 1);
  REQUIRE(segs.size() == 1);
  CHECK(segs[0].current == Heading::west);
  CHECK(segs[0].rect == Rect{0, 10, 3, 10});
}

TEST_CASE("Outline segments split where a side tile changes", OUTLINE_TAGS) {
  // Heading north along x = 3, the outside changes from the m2c tile to
  // space at y = 4: two north segments.
  Scene s({}, {}, {{"metal1", Rect{0, 0, 3, 10}}, {"m2c", Rect{3, 0, 6, 4}}});
  const auto segs = trace(s, db::Point{3, 0}, s.t.mask({"metal1"}), Heading::north, 2);
  REQUIRE(segs.size() == 2);
  CHECK((segs[0].current == Heading::north && segs[0].rect == Rect{3, 0, 3, 4}));
  CHECK((segs[1].current == Heading::north && segs[1].rect == Rect{3, 4, 3, 10}));
  CHECK(s.planes->plane(s.t.plane("metal1")).type_at(db::Point{4, 1}) == s.t.type("m2c"));
}

TEST_CASE("Outline trace ends after one revolution", OUTLINE_TAGS) {
  // The space around a wire, traced with a visitor that never stops: one
  // segment per side of the wire, then the trace ends instead of going
  // round forever as Magic's would.
  Scene s({}, {}, {{"metal1", Rect{0, 0, 3, 10}}});
  std::vector<Heading> headings;
  plow::trace_outline(*s.planes, s.t.plane("metal1"), db::Point{0, 0}, kSpaceOnly, Heading::north,
                      plow::kAllHeadings, [&](const OutlineSegment& seg) {
                        headings.push_back(seg.current);
                        return false;
                      });
  CHECK(headings == std::vector<Heading>{Heading::north, Heading::east, Heading::south, Heading::west});
}

TEST_CASE("Wide wire keeps its width", WIDTH_TAGS) {
  Scene s({}, "    width metal1 3 \"w\"\n", {{"metal1", Rect{10, 0, 18, 20}}});
  const Edge e = s.edge("metal1", 10, 0, 20, 20, "space", "metal1");
  const auto rules = plow::real_width_rules(*s.planes, *s.rules->plow_rules(), e);
  REQUIRE(rules.size() == 1);
  CHECK(rules[0].dist == 8);
  auto ctx = s.context();
  plow::umbra(ctx, e, rules);
  REQUIRE(s.queued.size() == 1);
  CHECK(s.has(18, 0, 20, 28));
}

TEST_CASE("Width of a narrow wire is its width", WIDTH_TAGS) {
  Scene s({}, {}, {{"metal1", Rect{10, 0, 13, 20}}});
  const Edge e = s.edge("metal1", 10, 0, 20, 20, "space", "metal1");
  CHECK(plow::find_width(*s.planes, e, s.t.mask({"metal1"}), s.planes->cell_bbox()).width == 3);
  const Edge back = s.edge("metal1", 13, 0, 20, 13, "metal1", "space");
  CHECK(plow::find_width_back(*s.planes, back, s.t.mask({"metal1"}), s.planes->cell_bbox()).width == 3);
}

TEST_CASE("Width of a short wide wire is its height", WIDTH_TAGS) {
  Scene s({}, {}, {{"metal1", Rect{10, 0, 20, 4}}});
  const Edge e = s.edge("metal1", 10, 0, 4, 20, "space", "metal1");
  const auto found = plow::find_width(*s.planes, e, s.t.mask({"metal1"}), s.planes->cell_bbox());
  CHECK(found.width == 4);
  CHECK(found.area == Rect{10, 0, 14, 4});
}

TEST_CASE("Width search beyond the loaded area needs no retry", WIDTH_TAGS) {
  // The first estimate (u = 100) spans y -96..100, far outside the loaded
  // area (the cell grown by the halo), where Magic would yank more and
  // retry; the working planes hold the whole cell, so the first search
  // gives the retried answer.
  Scene s({}, "    width metal1 3 \"w\"\n", {{"metal1", Rect{0, 0, 100, 4}}});
  CHECK(s.planes->loaded_area().y0 > -96);
  const Edge e = s.edge("metal1", 0, 0, 4, 10, "space", "metal1");
  const auto found = plow::find_width(*s.planes, e, s.t.mask({"metal1"}), s.planes->cell_bbox());
  CHECK(found.width == 4);
  CHECK(found.area == Rect{0, 0, 4, 4});
  const auto rules = plow::real_width_rules(*s.planes, *s.rules->plow_rules(), e);
  REQUIRE(rules.size() == 1);
  CHECK(rules[0].dist == 4);
}
