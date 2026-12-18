// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The corner-stitched plane: canonical decomposition, Magic's enumeration
// order, split tiles (layout-geometry-model), triangle painting and split
// merging (layout-paint-semantics), and the M0 testing-strategy property
// tests (paint order independence with canonical decomposition, erase after
// paint), checked against the reference model of db_fixture.hpp.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <vector>

#include "db_fixture.hpp"
#include "hefesto/db/diag_codes.hpp"
#include "hefesto/db/plane.hpp"

namespace db = hefesto::db;
namespace tech = hefesto::tech;
using db::Rect;
using db::test::paint_row_of;
using db::test::rects;

namespace {

constexpr tech::TileType kM1 = 20;
constexpr tech::TileType kM2 = 21;

void paint(db::Plane& p, const Rect& r, tech::TileType t = kM1) {
  REQUIRE(p.paint(r, paint_row_of(t)).ok());
}

void tri(db::Plane& p, const Rect& r, db::TriangleCorner corner, tech::TileType t = kM1) {
  const db::TriangleSide side = db::triangle_side(corner);
  REQUIRE(p.paint_triangle(r, side.diagonal, side.right_side, paint_row_of(t)).ok());
}

std::vector<db::TileView> split_tiles(const db::Plane& p) {
  std::vector<db::TileView> out;
  for (const auto& t : db::test::tiles(p)) {
    if (t.split) {
      out.push_back(t);
    }
  }
  return out;
}

}  // namespace

#define GEO "[cap:layout-geometry-model]"
#define NM "[cap:layout-paint-semantics]"

TEST_CASE("adjacent rectangles merge horizontally", GEO "[req:Canonical maximal-horizontal-strip decomposition]") {
  db::Plane p;
  paint(p, {0, 0, 10, 10});
  paint(p, {10, 0, 20, 10});
  CHECK(rects(p) == std::vector<Rect>{{0, 0, 20, 10}});
}

TEST_CASE("stacked rectangles merge vertically only when aligned",
          GEO "[req:Canonical maximal-horizontal-strip decomposition]") {
  db::Plane a;
  paint(a, {0, 0, 10, 10});
  paint(a, {0, 10, 10, 20});
  CHECK(rects(a) == std::vector<Rect>{{0, 0, 10, 20}});
  db::Plane b;
  paint(b, {0, 0, 10, 10});
  paint(b, {5, 10, 15, 20});
  CHECK(rects(b) == std::vector<Rect>{{5, 10, 15, 20}, {0, 0, 10, 10}});
}

TEST_CASE("decomposition is independent of paint history",
          GEO "[req:Canonical maximal-horizontal-strip decomposition]") {
  db::Plane a;
  paint(a, {0, 0, 20, 10});
  paint(a, {0, 10, 10, 20});
  db::Plane b;
  paint(b, {0, 0, 10, 20});
  paint(b, {10, 0, 20, 10});
  const std::vector<Rect> expected{{0, 10, 10, 20}, {0, 0, 20, 10}};
  CHECK(rects(a) == expected);
  CHECK(rects(b) == expected);
}

TEST_CASE("enumeration is a tree walk, not a raster scan", GEO "[req:Tile enumeration order]") {
  db::Plane p;
  paint(p, {20, 0, 30, 30});  // X
  paint(p, {0, 20, 10, 30});  // Y
  paint(p, {0, 0, 10, 10});   // Z
  CHECK(rects(p) == std::vector<Rect>{{0, 20, 10, 30}, {0, 0, 10, 10}, {20, 0, 30, 30}});
}

TEST_CASE("simple raster-like enumeration", GEO "[req:Tile enumeration order]") {
  db::Plane p;
  paint(p, {0, 20, 10, 30});
  paint(p, {0, 0, 10, 10});
  paint(p, {20, 0, 30, 10});
  CHECK(rects(p) == std::vector<Rect>{{0, 20, 10, 30}, {0, 0, 10, 10}, {20, 0, 30, 10}});
}

TEST_CASE("the type filter never changes the traversal", GEO "[req:Tile enumeration order]") {
  db::Plane p;
  paint(p, {20, 0, 30, 30}, kM1);
  paint(p, {0, 20, 10, 30}, kM2);
  paint(p, {0, 0, 10, 10}, kM1);
  CHECK(rects(p, tech::TypeMask::of(kM1)) == std::vector<Rect>{{0, 0, 10, 10}, {20, 0, 30, 30}});
  CHECK(rects(p, tech::TypeMask::of(kM2)) == std::vector<Rect>{{0, 20, 10, 30}});
}

// The reference is db_fixture.hpp's raster model of the spec's enumeration
// order (written from the spec text), not Magic itself; the comparison with
// Magic's own output is golden case MODEL-G-005 (CI capture).
TEST_CASE("30-rectangle stress order matches the reference tree walk", GEO "[req:Tile enumeration order]") {
  db::test::Lcg rng(12345);  // portable fixed seed: same history on every platform
  db::Plane p;
  db::test::Raster ref(Rect{-2, -2, 50, 50});
  for (int i = 0; i < 30; ++i) {
    const int x = rng.uniform(0, 36);
    const int y = rng.uniform(0, 36);
    const int w = rng.uniform(1, 9);
    const int h = rng.uniform(1, 9);
    const Rect r{x, y, x + w, y + h};
    paint(p, r);
    ref.paint(r, kM1);
  }
  CHECK(rects(p) == ref.non_space_order());
}

TEST_CASE("property: paint order independence with canonical decomposition",
          GEO "[req:Canonical maximal-horizontal-strip decomposition]") {
  db::test::Lcg rng(777);
  for (int trial = 0; trial < 40; ++trial) {
    std::vector<Rect> shapes;
    for (int i = 0; i < 12; ++i) {
      const int x = rng.uniform(0, 24);
      const int y = rng.uniform(0, 24);
      const int w = rng.uniform(1, 8);
      const int h = rng.uniform(1, 8);
      shapes.push_back(Rect{x, y, x + w, y + h});
    }
    db::Plane forward;
    db::test::Raster ref(Rect{-2, -2, 36, 36});
    for (const Rect& r : shapes) {
      paint(forward, r);
      ref.paint(r, kM1);
    }
    rng.shuffle(shapes);
    db::Plane shuffled;
    for (const Rect& r : shapes) {
      paint(shuffled, r);
    }
    const auto expected = ref.non_space_order();
    REQUIRE(rects(forward) == expected);
    REQUIRE(rects(shuffled) == expected);
  }
}

TEST_CASE("property: erase after paint restores the canonical plane",
          GEO "[req:Canonical maximal-horizontal-strip decomposition]") {
  db::test::Lcg rng(4242);
  for (int trial = 0; trial < 40; ++trial) {
    db::Plane p;
    db::test::Raster ref(Rect{-2, -2, 38, 38});
    for (int i = 0; i < 10; ++i) {
      const int x = rng.uniform(0, 24);
      const int y = rng.uniform(0, 24);
      const int w = rng.uniform(1, 10);
      const int h = rng.uniform(1, 10);
      const Rect r{x, y, x + w, y + h};
      const bool erase = (i % 3) == 2;
      REQUIRE(p.paint(r, erase ? db::test::erase_row_of(kM1) : paint_row_of(kM1)).ok());
      erase ? ref.erase(r, kM1) : ref.paint(r, kM1);
    }
    REQUIRE(rects(p) == ref.non_space_order());
    // Erasing everything that was painted leaves the single space tile.
    REQUIRE(p.paint(Rect{-5, -5, 40, 40}, db::test::erase_row_of(kM1)).ok());
    CHECK(p.empty());
    CHECK(p.tile_count() == 1);
  }
}

TEST_CASE("whole-plane rectangle and plane limits", GEO "[req:Integer database coordinate space]") {
  static_assert(db::whole_plane() == Rect{-1073741818, -1073741818, 1073741818, 1073741818});
  db::Plane p;
  const auto status = p.paint(Rect{0, 0, 1073741820, 10}, paint_row_of(kM1));
  REQUIRE_FALSE(status.ok());
  CHECK(status.error().code == db::codes::kGeometryOutsidePlane);
  CHECK(p.empty());
  CHECK(p.tile_count() == 1);
}

TEST_CASE("paint and erase reaching the plane edge", GEO "[req:Integer database coordinate space]") {
  // Regression: the split-tile merge after a paint looked one unit beyond
  // the painted area, into the boundary tiles, when the area touched the
  // plane edge without being the whole plane.
  const Rect bottom{db::kPlaneMin, db::kPlaneMin, db::kPlaneMax, 0};
  db::Plane p;
  paint(p, bottom);
  CHECK(rects(p) == std::vector<Rect>{bottom});
  REQUIRE(p.paint(bottom, db::test::erase_row_of(kM1)).ok());
  CHECK(p.empty());
  tri(p, Rect{db::kPlaneMin, db::kPlaneMin, db::kPlaneMin + 10, db::kPlaneMin + 10}, db::TriangleCorner::sw);
  CHECK(split_tiles(p).size() == 1);
}

TEST_CASE("a fresh plane is one space tile", GEO "[req:Plane model]") {
  db::Plane p;
  const auto all = db::test::tiles(p, tech::TypeMask::all());
  REQUIRE(all.size() == 1);
  // As in Magic (DBNewPlane): from the usable-plane corner up to INFINITY,
  // where the boundary tiles start.
  CHECK(all[0].area == Rect{db::kPlaneMin, db::kPlaneMin, db::kInfinity, db::kInfinity});
  CHECK(all[0].type == tech::kSpace);
  CHECK(p.type_at({5, 5}) == tech::kSpace);
}

TEST_CASE("triangle written with its right-angle corner", GEO "[req:Non-Manhattan (split tile) geometry]") {
  db::Plane p;
  tri(p, {0, 0, 10, 10}, db::TriangleCorner::nw);
  const auto s = split_tiles(p);
  REQUIRE(s.size() == 1);
  CHECK(s[0].area == Rect{0, 0, 10, 10});
  CHECK(s[0].left_type == kM1);
  CHECK(s[0].right_type == tech::kSpace);
  CHECK(db::triangle_corner(s[0].diagonal, s[0].right_side) == db::TriangleCorner::nw);
  CHECK(p.type_at({1, 8}) == kM1);
  CHECK(p.type_at({8, 1}) == tech::kSpace);
}

TEST_CASE("both halves equal collapse to a rectangle", GEO "[req:Non-Manhattan (split tile) geometry]") {
  db::Plane p;
  tri(p, {0, 0, 10, 10}, db::TriangleCorner::nw);
  tri(p, {0, 0, 10, 10}, db::TriangleCorner::se);
  CHECK(split_tiles(p).empty());
  CHECK(rects(p) == std::vector<Rect>{{0, 0, 10, 10}});
}

TEST_CASE("triangle on an empty plane", NM "[req:Non-Manhattan painting]") {
  db::Plane p;
  tri(p, {0, 0, 10, 10}, db::TriangleCorner::nw);
  const auto all = db::test::tiles(p);
  REQUIRE(all.size() == 1);
  CHECK(all[0].split);
  CHECK(all[0].diagonal == db::Diagonal::ne_sw);
  CHECK_FALSE(all[0].right_side);
}

TEST_CASE("an opposite triangle one unit wide is filled and reported off grid", NM "[req:Non-Manhattan painting]") {
  // DBNMPaintPlane0 returns 1 when it has to fill a 1-wide area instead of
  // quartering it; the DRC flattening turns that into a why-5 error
  // (golden DRC-NMG-1).
  db::Plane p;
  const db::TriangleSide first = db::triangle_side(db::TriangleCorner::nw);
  bool off_grid = true;
  REQUIRE(p.paint_triangle({0, 0, 1, 4}, first.diagonal, first.right_side, paint_row_of(kM1), true, &off_grid).ok());
  CHECK_FALSE(off_grid);
  const db::TriangleSide opposite = db::triangle_side(db::TriangleCorner::ne);
  REQUIRE(p.paint_triangle({0, 0, 1, 4}, opposite.diagonal, opposite.right_side, paint_row_of(kM1), true, &off_grid)
              .ok());
  CHECK(off_grid);
  CHECK(rects(p) == std::vector<Rect>{{0, 0, 1, 4}});
}

TEST_CASE("triangle over existing paint splits at integer crossings", NM "[req:Non-Manhattan painting]") {
  db::Plane p;
  paint(p, {0, 5, 10, 10});
  tri(p, {0, 0, 10, 10}, db::TriangleCorner::nw);
  const auto all = db::test::tiles(p);
  std::vector<Rect> plain;
  std::vector<db::TileView> triangles;
  for (const auto& t : all) {
    (t.split ? triangles.push_back(t) : plain.push_back(t.area));
  }
  CHECK(plain == std::vector<Rect>{{0, 5, 10, 10}});
  REQUIRE(triangles.size() == 1);
  CHECK(triangles[0].area == Rect{0, 0, 5, 5});
  CHECK(db::triangle_corner(triangles[0].diagonal, triangles[0].right_side) == db::TriangleCorner::nw);
}

TEST_CASE("rounding of non-integer crossings follows Magic", NM "[req:Non-Manhattan painting]") {
  // MODEL-G-021: a stripe at y 1..2 cuts the triangle (0,0)-(10,3); the '/'
  // diagonal crosses y=1 at 10/3 -> 3 and y=2 at 20/3 -> 7 (rounded).
  db::Plane p;
  paint(p, {0, 1, 10, 2}, kM2);
  tri(p, {0, 0, 10, 3}, db::TriangleCorner::se, kM1);  // right side of '/'
  std::vector<Rect> plain;
  std::vector<Rect> triangles;
  for (const auto& t : db::test::tiles(p, tech::TypeMask::of(kM1))) {
    if (t.split) {
      CHECK(db::triangle_corner(t.diagonal, t.right_side) == db::TriangleCorner::se);
      triangles.push_back(t.area);
    } else {
      plain.push_back(t.area);
    }
  }
  const auto sorted = [](std::vector<Rect> v) {
    std::sort(v.begin(), v.end(), [](const Rect& a, const Rect& b) { return a.y0 != b.y0 ? a.y0 < b.y0 : a.x0 < b.x0; });
    return v;
  };
  CHECK(sorted(plain) == std::vector<Rect>{{3, 0, 10, 1}, {7, 1, 10, 2}});
  CHECK(sorted(triangles) == std::vector<Rect>{{0, 0, 3, 1}, {3, 1, 7, 2}, {7, 2, 10, 3}});
  CHECK(p.type_at({0, 1}) == kM2);
  CHECK(p.type_at({0, 2}) == tech::kSpace);
}

TEST_CASE("opposite-diagonal overlap quarters the area", NM "[req:Non-Manhattan painting]") {
  db::Plane p;
  tri(p, {0, 0, 10, 10}, db::TriangleCorner::nw);
  tri(p, {0, 0, 10, 10}, db::TriangleCorner::ne);
  // Both triangles cover the upper half; the lower-left/lower-right corners
  // keep space.
  CHECK(p.type_at({5, 9}) == kM1);
  CHECK(p.type_at({0, 9}) == kM1);
  CHECK(p.type_at({9, 9}) == kM1);
  CHECK(p.type_at({5, 0}) == tech::kSpace);
  // A 1-unit-high box cannot be quartered: the rectangle is filled (Q-MODEL-4).
  db::Plane q;
  tri(q, {0, 0, 5, 1}, db::TriangleCorner::nw);
  tri(q, {0, 0, 5, 1}, db::TriangleCorner::ne);
  CHECK(rects(q) == std::vector<Rect>{{0, 0, 5, 1}});
}

TEST_CASE("two collinear triangles merge into one", NM "[req:Split tile merging]") {
  db::Plane p;
  tri(p, {0, 0, 5, 5}, db::TriangleCorner::nw);
  tri(p, {5, 5, 10, 10}, db::TriangleCorner::nw);
  paint(p, {0, 5, 5, 10});
  const auto s = split_tiles(p);
  REQUIRE(s.size() == 1);
  CHECK(s[0].area == Rect{0, 0, 10, 10});
  CHECK(db::triangle_corner(s[0].diagonal, s[0].right_side) == db::TriangleCorner::nw);
}

TEST_CASE("a clone keeps merging the split tiles it copied", NM "[req:Split tile merging]") {
  // Merging skips planes that never had a split tile (security fix M6-S2,
  // below); a clone of a plane that had one must still merge them.
  db::Plane p;
  const db::TriangleSide nw = db::triangle_side(db::TriangleCorner::nw);
  REQUIRE(p.paint_triangle({0, 0, 5, 5}, nw.diagonal, nw.right_side, paint_row_of(kM1), true, nullptr,
                           db::PaintMerge::none)
              .ok());
  REQUIRE(p.paint_triangle({5, 5, 10, 10}, nw.diagonal, nw.right_side, paint_row_of(kM1), true, nullptr,
                           db::PaintMerge::none)
              .ok());
  REQUIRE(p.paint({0, 5, 5, 10}, paint_row_of(kM1), db::PaintMerge::none).ok());
  db::Plane c = p.clone();
  REQUIRE(split_tiles(c).size() == 2);
  c.merge_split_tiles({0, 0, 10, 10});
  const auto s = split_tiles(c);
  REQUIRE(s.size() == 1);
  CHECK(s[0].area == Rect{0, 0, 10, 10});
}

TEST_CASE("security fix M6-S2: paints beside a long row of tiles do not walk the row",
          NM "[req:Split tile merging][regression]") {
  // fuzz_def_reader timeout (CI run 45720998038): a DEF via of 3 x 21000
  // cuts. Each cell paint runs DBMergeNMTiles over its area grown by one
  // unit; the walk enters the row below the strip over the area at the
  // row's left end and crosses every tile before the area, so repainting
  // n tiles of a row cost about n^2 steps (the read took 79 s in a debug
  // build). A plane that never had a split tile has nothing to merge and
  // is no longer walked: the repaints cost what the bare paints cost.
  constexpr int n = 40000;
  using Clock = std::chrono::steady_clock;
  db::Plane p;
  const auto bare_start = Clock::now();
  for (int i = 0; i < n; ++i) {
    REQUIRE(p.paint({20 * i, 0, 20 * i + 10, 10}, paint_row_of(kM1), db::PaintMerge::none).ok());
  }
  const auto bare = Clock::now() - bare_start;
  const auto merged_start = Clock::now();
  for (int i = 0; i < n; ++i) {
    REQUIRE(p.paint({20 * i, 0, 20 * i + 10, 10}, paint_row_of(kM2)).ok());
  }
  const auto merged = Clock::now() - merged_start;
  CHECK(p.tile_count() == 2 * static_cast<std::size_t>(n) + 3);
  CHECK(p.type_at({20 * (n - 1), 0}) == kM2);
  // Linear: a small multiple of the bare paints (about 1x); the walk made
  // it thousands of times more.
  CHECK(merged < 10 * bare + std::chrono::milliseconds{200});
}

TEST_CASE("enumeration reports a split tile once per matching side", GEO "[req:Tile enumeration order]") {
  db::Plane p;
  tri(p, {0, 0, 10, 10}, db::TriangleCorner::sw, kM1);
  tri(p, {0, 0, 10, 10}, db::TriangleCorner::ne, kM2);
  const auto both = db::test::tiles(p);
  REQUIRE(both.size() == 2);
  CHECK_FALSE(both[0].right_side);  // left part first
  CHECK(both[0].type == kM1);
  CHECK(both[1].right_side);
  CHECK(both[1].type == kM2);
  // A search area entirely beyond the diagonal skips that side.
  std::vector<db::TileView> found;
  p.enumerate(Rect{8, 8, 10, 10}, tech::TypeMask::of(kM1), [&](const db::TileView& t) {
    found.push_back(t);
    return true;
  });
  CHECK(found.empty());
}

TEST_CASE("clone copies every tile", GEO "[req:Plane model]") {
  db::Plane p;
  paint(p, {0, 0, 10, 10});
  tri(p, {20, 0, 30, 10}, db::TriangleCorner::ne);
  const db::Plane c = p.clone();
  CHECK(db::test::tiles(c) == db::test::tiles(p));
  CHECK(c.bounding_box() == Rect{0, 0, 30, 10});
}

TEST_CASE("enumerating out to the infinities visits the plane's tiles", GEO "[req:Tile enumeration order]") {
  // Regression (M2 SHELL report): an area out to +-kInfinity reached past
  // the boundary tiles and crashed; it is clamped to the plane.
  db::Plane p;
  paint(p, {0, 0, 10, 10});
  tri(p, {20, 0, 30, 10}, db::TriangleCorner::sw);
  const Rect everything{db::kMinusInfinity, db::kMinusInfinity, db::kInfinity, db::kInfinity};
  std::vector<Rect> seen;
  CHECK(p.enumerate(everything, tech::TypeMask::of(kM1), [&](const db::TileView& t) {
    seen.push_back(t.area);
    return true;
  }));
  CHECK(seen.size() == 2);
  const db::TriangleSide side = db::triangle_side(db::TriangleCorner::sw);
  CHECK(p.enumerate_triangle(everything, side.diagonal, side.right_side, tech::TypeMask::of(kM1),
                             [](const db::TileView&) { return true; }));  // no crash
}

namespace {

// Paints `t` only where there is space (a .mag paint of one type of a
// section's type list).
db::PaintRow fill_space_row(tech::TileType t) {
  db::PaintRow row{};
  for (std::size_t i = 0; i < row.size(); ++i) {
    row[i] = static_cast<tech::TileType>(i);
  }
  row[tech::kSpace] = t;
  return row;
}

// The paints of fuzz_mag_reader's regression-26fd2417 seed on one plane,
// with its `magscale` factor k: two triangles on `/` (0,0)-(30k,10k), then
// two on `\` (0,0)-(30k,17k). The `\` paints descend into a chain of
// sub-areas about 0.4k deep. Returns whether the last paint was off grid.
bool paint_crossed_triangles(db::Plane& p, int k) {
  const Rect slash{0, 0, 30 * k, 10 * k};
  const Rect back{0, 0, 30 * k, 17 * k};
  REQUIRE(p.paint_triangle(slash, db::Diagonal::ne_sw, true, fill_space_row(kM1)).ok());
  REQUIRE(p.paint_triangle(slash, db::Diagonal::ne_sw, true, fill_space_row(kM2)).ok());
  REQUIRE(p.paint_triangle(back, db::Diagonal::nw_se, true, fill_space_row(kM1)).ok());
  bool off_grid = false;
  REQUIRE(p.paint_triangle(back, db::Diagonal::nw_se, true, fill_space_row(kM2), true, &off_grid).ok());
  return off_grid;
}

}  // namespace

TEST_CASE("crossed triangles of moderate size are painted exactly", NM "[req:Non-Manhattan painting]") {
  constexpr int k = 200;
  db::Plane p;
  CHECK_FALSE(paint_crossed_triangles(p, k));
  CHECK(p.type_at({30 * k - 1, 1}) == kM1);       // below the `/` diagonal
  CHECK(p.type_at({10 * k, 17 * k - 1}) == kM1);  // above the `\` diagonal
  CHECK(p.type_at({1, 1}) == tech::kSpace);
  CHECK(p.type_at({1, 12 * k}) == tech::kSpace);
}

TEST_CASE("a huge triangle over crossed triangles does not overflow the stack", NM "[req:Non-Manhattan painting]") {
  // fuzz_mag_reader: with `magscale 8888882 2` the `\` paint recursed about
  // two million levels deep in DBNMPaintPlane0 and overflowed the stack.
  // The sub-areas now live on the heap, and past 512 of them a piece left
  // on the diagonal is filled and reported off grid (Q-MODEL-34).
  constexpr int k = 4444441;
  db::Plane p;
  CHECK(paint_crossed_triangles(p, k));
  CHECK(p.type_at({30 * k - 1, 1}) == kM1);
  CHECK(p.type_at({10 * k, 17 * k - 1}) == kM1);
  CHECK(p.type_at({1, 1}) == tech::kSpace);
  CHECK(p.tile_count() < 4 * 512);
}

TEST_CASE("repainting a huge triangle over crossed triangles stays within the work bound",
          NM "[req:Non-Manhattan painting][regression]") {
  // fuzz_mag_reader timeout (CI run 43648522848): a .mag file with
  // `magscale 8888882 2` paints the crossed triangles again for every type
  // and plane. Each paint descended into the whole chain of sub-areas the
  // limit allowed, every level working next to the tiles the levels above
  // it left, so one paint cost the square of the limit and the read took
  // about 10 s in a debug build (Q-MODEL-35). The split tiles one paint
  // fractures and joins measure that work.
  constexpr int k = 4444441;
  const Rect back{0, 0, 30 * k, 17 * k};
  db::Plane p;
  REQUIRE(paint_crossed_triangles(p, k));
  std::size_t most = 0;
  for (const tech::TileType t : {kM1, kM2, kM1, kM2}) {
    std::vector<db::SplitEdit> log;
    p.record_splits(&log);
    db::PaintRow row = fill_space_row(t);
    row[t == kM1 ? kM2 : kM1] = t;  // paints over the other type as well
    REQUIRE(p.paint_triangle(back, db::Diagonal::nw_se, true, row).ok());
    p.record_splits(nullptr);
    most = std::max(most, log.size());
  }
  // About 700 split edits and 2000 tiles with the limit at 512; with 4096,
  // 7500 edits in one paint and 15600 tiles.
  CHECK(most < 2 * 512);
  CHECK(p.tile_count() < 8 * 512);
}

TEST_CASE("security fix M5-S10: a paint over a column of strips merges them in linear time",
          GEO "[req:Canonical maximal-horizontal-strip decomposition][regression]") {
  // fuzz_cif_reader timeout (CI run 45720998038): a comb of n teeth cuts the
  // space beside it into 2n strips. Painting a rectangle over them changes
  // the strips top-down and merges each into the tile above it, which by
  // then has every tooth above it along its left side; TiJoinY re-stitched
  // those for every strip, about n^2 steps. The merge now keeps the tile
  // with more side neighbours (the same geometry), so the paint costs about
  // what painting the comb cost.
  constexpr int n = 20000;
  using Clock = std::chrono::steady_clock;
  db::Plane p;
  const auto comb_start = Clock::now();
  for (int i = 0; i < n; ++i) {
    paint(p, {0, 2 * i, 1, 2 * i + 1});
  }
  const auto comb = Clock::now() - comb_start;
  const auto column_start = Clock::now();
  paint(p, {1, 0, 2, 2 * n}, kM2);
  const auto column = Clock::now() - column_start;
  std::vector<db::TileView> painted;
  for (const auto& t : db::test::tiles(p)) {
    if (t.type == kM2) {
      painted.push_back(t);
    }
  }
  REQUIRE(painted.size() == 1);
  CHECK(painted[0].area == Rect{1, 0, 2, 2 * n});
  CHECK(p.type_at({0, 2 * (n - 1)}) == kM1);
  // Linear: below the comb's n paints; the quadratic merge took hundreds
  // of times more.
  CHECK(column < comb + std::chrono::milliseconds{200});
}

namespace {

// The bounding box of every non-space tile, enumerated one by one.
Rect bbox_of_tiles(const db::Plane& p) {
  Rect box;
  for (const auto& t : db::test::tiles(p)) {
    box = db::include(box, t.area);
  }
  return box;
}

}  // namespace

TEST_CASE("property: the bounding box read from the plane's sides is the non-space tiles' box",
          GEO "[req:Plane model]") {
  db::test::Lcg rng(9090);
  for (int trial = 0; trial < 60; ++trial) {
    db::Plane p;
    for (int i = 0; i < 12; ++i) {
      const int x = rng.uniform(-20, 20);
      const int y = rng.uniform(-20, 20);
      const Rect r{x, y, x + rng.uniform(1, 12), y + rng.uniform(1, 12)};
      const tech::TileType type = rng.uniform(0, 1) == 0 ? kM1 : kM2;
      switch (rng.uniform(0, 3)) {
        case 0:
          REQUIRE(p.paint(r, db::test::erase_row_of(type)).ok());
          break;
        case 1:
          tri(p, r, static_cast<db::TriangleCorner>(rng.uniform(0, 3)), type);
          break;
        default:
          paint(p, r, type);
          break;
      }
      CHECK(p.bounding_box() == bbox_of_tiles(p));
    }
  }
  // Paint reaching each edge of the plane.
  db::Plane edges;
  paint(edges, {db::kPlaneMin, 0, 5, 5});
  CHECK(edges.bounding_box() == bbox_of_tiles(edges));
  paint(edges, {0, db::kPlaneMin, 5, 5});
  paint(edges, {0, 0, db::kPlaneMax, 5});
  paint(edges, {0, 0, 5, db::kPlaneMax});
  CHECK(edges.bounding_box() == Rect{db::kPlaneMin, db::kPlaneMin, db::kPlaneMax, db::kPlaneMax});
  CHECK(edges.bounding_box() == bbox_of_tiles(edges));
  CHECK(db::Plane{}.bounding_box().is_null());
}

TEST_CASE("the bounding box does not visit every tile", GEO "[req:Plane model]") {
  // Regression (PR #206 linux-tsan): every paint command recomputes the cell's
  // bounding box, which visited every tile of every plane, so painting n
  // separate squares one by one took O(n^2) ("snapshot_paint past the
  // memory-limit cap fails with PLUGIN-SCR-005", 32768 paints, ran past
  // 600 s under ThreadSanitizer). A row of squares is three bands of the
  // plane however many squares it holds: 64 times the squares must not take
  // anywhere near 64 times as long (floored at 2 ms against timer noise).
  const auto seconds = [](int squares) {
    db::Plane p;
    for (int i = 0; i < squares; ++i) {
      paint(p, {2 * i, 0, 2 * i + 1, 1});
    }
    Rect box;
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 2000; ++i) {
      box = db::include(box, p.bounding_box());
    }
    const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    CHECK(box == Rect{0, 0, 2 * squares - 1, 1});
    return elapsed;
  };
  const double small = seconds(500);
  const double large = seconds(32000);
  INFO("500 squares " << small << " s, 32000 squares " << large << " s");
  CHECK(large / std::max(small, 0.002) < 8.0);
}
