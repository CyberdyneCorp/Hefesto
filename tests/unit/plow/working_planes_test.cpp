// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// plow::WorkingPlanes (capability plow, "Working representation and final
// geometry", "Incremental loading of the working planes"; m12-plowing
// tasks.md 5.2, 5.3): the canonical-frame transforms, whole-cell loading,
// the cell plane of use boxes, the split-tile report, trail and lead, and
// plowMoveEdge with its splits and merges.
// Owner: PLANE.

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <vector>

#include "hefesto/db/cell.hpp"
#include "hefesto/db/plane.hpp"
#include "hefesto/plow/plane/working_planes.hpp"

namespace db = hefesto::db;
namespace plow = hefesto::plow;
namespace tech = hefesto::tech;
using db::Rect;
using plow::PlowDirection;

#define FINAL_TAGS "[cap:plow][req:Working representation and final geometry]"
#define LOAD_TAGS "[cap:plow][req:Incremental loading of the working planes]"

namespace {

constexpr tech::PlaneId kM1 = 7;
constexpr std::size_t kPlanes = 8;
constexpr tech::TileType kMetal1 = 20;

db::PaintRow paint_of(tech::TileType t) {
  db::PaintRow row{};
  row.fill(t);
  return row;
}

std::unique_ptr<db::CellDef> cell_with(const std::vector<Rect>& metal1) {
  auto def = std::make_unique<db::CellDef>("plowed", kPlanes);
  Rect bbox;
  for (const Rect& r : metal1) {
    REQUIRE(def->plane(kM1).paint(r, paint_of(kMetal1)).ok());
    bbox = db::include(bbox, r);
  }
  def->set_bboxes(bbox, bbox);
  return def;
}

std::vector<Rect> rects(const db::Plane& plane) {
  std::vector<Rect> out;
  tech::TypeMask types = tech::TypeMask::all();
  types.clear_type(tech::kSpace);
  plane.enumerate(db::whole_plane(), types, [&](const db::TileView& t) {
    out.push_back(t.area);
    return true;
  });
  return out;
}

plow::Edge edge(db::Coord x, db::Coord ybot, db::Coord ytop, db::Coord newx) {
  plow::Edge e;
  e.x = x;
  e.newx = newx;
  e.ybot = ybot;
  e.ytop = ytop;
  e.plane = kM1;
  return e;
}

constexpr PlowDirection kAll[] = {PlowDirection::north, PlowDirection::south, PlowDirection::east,
                                  PlowDirection::west};

}  // namespace

TEST_CASE("canonical-frame transforms round trip", FINAL_TAGS) {
  const Rect r{3, -7, 11, 20};
  for (const PlowDirection d : kAll) {
    CHECK(db::apply(plow::from_canonical(d), db::apply(plow::to_canonical(d), r)) == r);
  }
  // The plow direction becomes +x.
  CHECK(db::apply(plow::to_canonical(PlowDirection::north), db::Point{0, 1}) == db::Point{1, 0});
  CHECK(db::apply(plow::to_canonical(PlowDirection::south), db::Point{0, -1}) == db::Point{1, 0});
  CHECK(db::apply(plow::to_canonical(PlowDirection::west), db::Point{-1, 0}) == db::Point{1, 0});
  CHECK(db::apply(plow::to_canonical(PlowDirection::east), db::Point{1, 0}) == db::Point{1, 0});
}

TEST_CASE("a loaded plane equals the cell's paint in the frame", LOAD_TAGS) {
  // An L and a separate bar: rotation changes the strip decomposition.
  const auto def = cell_with({{0, 0, 20, 10}, {0, 10, 10, 20}, {30, 0, 33, 40}});
  for (const PlowDirection d : kAll) {
    INFO(static_cast<int>(d));
    plow::WorkingPlanes w(*def, kPlanes, d, Rect{}, 5);
    db::Plane expected;
    for (const Rect& r : rects(def->plane(kM1))) {
      REQUIRE(expected.paint(db::apply(plow::to_canonical(d), r), paint_of(kMetal1)).ok());
    }
    CHECK(rects(w.plane(kM1)) == rects(expected));
    CHECK(w.loaded_area() == db::expand(db::apply(plow::to_canonical(d), def->bbox()), 5));
    CHECK_FALSE(w.has_split_tiles());
    // Unmoved: the final geometry is the loaded paint.
    std::vector<Rect> final_rects;
    for (const plow::FinalRect& f : w.final_geometry(kM1)) {
      CHECK(f.type == kMetal1);
      final_rects.push_back(f.area);
    }
    CHECK(final_rects == rects(expected));
  }
}

TEST_CASE("the loaded area joins the plow's area", LOAD_TAGS) {
  const auto def = cell_with({{0, 0, 10, 10}});
  plow::WorkingPlanes w(*def, kPlanes, PlowDirection::east, Rect{-50, 0, 40, 10}, 2);
  CHECK(w.loaded_area() == Rect{-52, -2, 42, 12});
}

TEST_CASE("uses appear as their boxes in the frame", LOAD_TAGS) {
  auto def = cell_with({{0, 0, 10, 10}});
  auto use = std::make_unique<db::CellUse>();
  use->id = "u1";
  use->bbox = Rect{20, 0, 30, 5};
  use->locked = true;
  def->uses().push_back(std::move(use));
  plow::WorkingPlanes w(*def, kPlanes, PlowDirection::north, Rect{}, 0);
  REQUIRE(w.uses().size() == 1);
  CHECK(w.uses()[0].id == "u1");
  CHECK(w.uses()[0].locked);
  CHECK(w.uses()[0].box == db::apply(plow::to_canonical(PlowDirection::north), Rect{20, 0, 30, 5}));
}

TEST_CASE("non-Manhattan paint is reported", "[cap:plow][req:Plowing limitations]") {
  auto def = cell_with({{0, 0, 10, 10}});
  REQUIRE(def->plane(kM1)
              .paint_triangle({20, 0, 30, 10}, db::Diagonal::ne_sw, false, paint_of(kMetal1), true, nullptr,
                              db::PaintMerge::none)
              .ok());
  def->set_bboxes(Rect{0, 0, 30, 10}, Rect{0, 0, 30, 10});
  plow::WorkingPlanes w(*def, kPlanes, PlowDirection::east, Rect{}, 1);
  CHECK(w.has_split_tiles());
}

TEST_CASE("Moving edges stretch and shift a tile", FINAL_TAGS) {
  const auto def = cell_with({{10, 0, 13, 20}});
  plow::WorkingPlanes w(*def, kPlanes, PlowDirection::east, Rect{}, 10);
  CHECK(w.trail_at(kM1, {10, 0}) == 10);
  CHECK(w.lead_at(kM1, {10, 0}) == 13);
  w.move_edge(edge(10, 0, 20, 20));
  w.move_edge(edge(13, 0, 20, 23));
  CHECK(w.trail_at(kM1, {10, 0}) == 20);
  CHECK(w.lead_at(kM1, {10, 0}) == 23);
  CHECK(w.final_geometry(kM1) == std::vector<plow::FinalRect>{{kMetal1, Rect{20, 0, 23, 20}}});
  // Original coordinates never change.
  CHECK(rects(w.plane(kM1)) == std::vector<Rect>{{10, 0, 13, 20}});
}

TEST_CASE("moving half an edge splits the tiles, the other half merges them back", FINAL_TAGS) {
  const auto def = cell_with({{10, 0, 13, 20}});
  plow::WorkingPlanes w(*def, kPlanes, PlowDirection::east, Rect{}, 10);
  w.move_edge(edge(10, 0, 10, 15));
  CHECK(rects(w.plane(kM1)) == std::vector<Rect>{{10, 10, 13, 20}, {10, 0, 13, 10}});
  CHECK(w.trail_at(kM1, {10, 0}) == 15);
  CHECK(w.trail_at(kM1, {10, 10}) == 10);
  // The space tiles to the left stay apart: their leads differ.
  CHECK(w.lead_at(kM1, {0, 0}) == 15);
  CHECK(w.lead_at(kM1, {0, 10}) == 10);
  w.move_edge(edge(10, 10, 20, 15));
  CHECK(rects(w.plane(kM1)) == std::vector<Rect>{{10, 0, 13, 20}});
  w.move_edge(edge(13, 0, 20, 18));
  CHECK(w.final_geometry(kM1) == std::vector<plow::FinalRect>{{kMetal1, Rect{15, 0, 18, 20}}});
}

TEST_CASE("an edge already far enough leaves the tiles alone", FINAL_TAGS) {
  const auto def = cell_with({{10, 0, 13, 20}});
  plow::WorkingPlanes w(*def, kPlanes, PlowDirection::east, Rect{}, 10);
  w.move_edge(edge(10, 0, 20, 15));
  w.move_edge(edge(10, 5, 15, 12));  // trail 15 >= 12: nothing to split
  CHECK(rects(w.plane(kM1)) == std::vector<Rect>{{10, 0, 13, 20}});
  CHECK(w.trail_at(kM1, {10, 7}) == 15);
}
