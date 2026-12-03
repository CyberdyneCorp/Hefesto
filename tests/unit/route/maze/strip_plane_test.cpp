// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The label planes' point lookup from a hint tile, the skipped paint that
// changes no label and the per-label paint rows (capability router-maze
// "Blockage model"; m10-plot-route task 14.2, round 5). None of them may
// change a tile the search sees, so each is checked against a plane
// searched or painted without it.
//
// Owner: MZ.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <random>
#include <vector>

#include "hefesto/db/plane.hpp"
#include "route/maze/strip_plane.hpp"

using namespace hefesto;
namespace detail = hefesto::route::maze::detail;

#define BLOCKAGE_REQ "[cap:router-maze][req:Blockage model]"

namespace {

// The tile an area search reports for the unit square at `p`, with no
// hint (the plane's own TiSrPoint start).
detail::StripTile searched(const detail::StripPlane& plane, db::Point p) {
  detail::StripTile found;
  plane.enumerate(db::Rect{p.x, p.y, p.x + 1, p.y + 1}, tech::TypeMask::all(), [&](const detail::StripTile& t) {
    found = t;
    return false;
  });
  return found;
}

// Every tile of the plane, in the stored plane's enumeration order.
std::vector<detail::StripTile> tiles_of(const detail::StripPlane& plane) {
  std::vector<detail::StripTile> out;
  plane.enumerate(db::whole_plane(), tech::TypeMask::all(), [&](const detail::StripTile& t) {
    out.push_back(t);
    return true;
  });
  return out;
}

bool same(const detail::StripTile& a, const detail::StripTile& b) { return a.r == b.r && a.type == b.type; }

bool same(const std::vector<detail::StripTile>& a, const std::vector<detail::StripTile>& b) {
  return std::equal(a.begin(), a.end(), b.begin(), b.end(),
                    [](const detail::StripTile& x, const detail::StripTile& y) { return same(x, y); });
}

struct Painter {
  std::mt19937 rng{11};
  std::uniform_int_distribution<int> coord{-120, 120};
  std::uniform_int_distribution<int> size{1, 30};
  std::uniform_int_distribution<int> label{0, 12};

  db::Rect rect() {
    const int x = coord(rng);
    const int y = coord(rng);
    return db::Rect{x, y, x + size(rng), y + size(rng)};
  }
  tech::TileType next_label() { return static_cast<tech::TileType>(label(rng)); }
};

}  // namespace

TEST_CASE("a hinted point lookup answers the tile an area search finds", BLOCKAGE_REQ) {
  for (const bool vertical : {false, true}) {
    detail::StripPlane plane(vertical);
    Painter paint;
    std::uniform_int_distribution<int> point(-160, 160);
    for (int round = 0; round < 200; ++round) {
      plane.paint(paint.rect(), detail::max_row(paint.next_label()));
      // Lookups in a row, so each starts from the tile the one before found
      // (neighbours, the same tile, far points).
      db::Point p{point(paint.rng), point(paint.rng)};
      for (int i = 0; i < 40; ++i) {
        const detail::StripTile hinted = plane.at(p);
        REQUIRE(same(hinted, searched(plane, p)));
        p = i % 3 == 0 ? db::Point{point(paint.rng), point(paint.rng)} : db::Point{hinted.r.x1, p.y};
        p.x = std::clamp(p.x, -200, 200);
      }
    }
  }
}

TEST_CASE("a point lookup beyond the plane answers a boundary tile, hint or not", BLOCKAGE_REQ) {
  for (const bool vertical : {false, true}) {
    detail::StripPlane plane(vertical);
    plane.paint(db::Rect{0, 0, 10, 10}, detail::max_row(detail::kBlocked));
    CHECK(plane.at({5, 5}).type == detail::kBlocked);
    CHECK(plane.at({db::kInfinity, 5}).type == detail::kBoundary);
    CHECK(plane.at({5, db::kMinusInfinity}).type == detail::kBoundary);
    CHECK(plane.at({5, 5}).type == detail::kBlocked);
    CHECK(plane.at({db::kPlaneMax, 0}).type == detail::kFree);  // the strip along the plane edge
  }
}

TEST_CASE("a copied or moved plane does not look up from the source's hint", BLOCKAGE_REQ) {
  detail::StripPlane source(false);
  source.paint(db::Rect{0, 0, 10, 10}, detail::max_row(detail::kBlocked));
  CHECK(source.at({5, 5}).type == detail::kBlocked);  // sets the source's hint
  detail::StripPlane copy(source);
  source.paint(db::Rect{-50, -50, 50, 50}, detail::max_row(detail::kFree));  // frees the hint's tile
  CHECK(copy.at({5, 5}).type == detail::kBlocked);
  CHECK(source.at({5, 5}).type == detail::kFree);
  detail::StripPlane moved(std::move(copy));
  CHECK(moved.at({20, 5}).type == detail::kFree);
  CHECK(same(moved.at({5, 5}), detail::StripTile{db::Rect{0, 0, 10, 10}, detail::kBlocked}));
  detail::StripPlane assigned(true);
  assigned = source;
  CHECK(assigned.at({5, 5}).type == detail::kFree);
}

TEST_CASE("a paint that changes no label leaves the plane's tiles and count unchanged", BLOCKAGE_REQ) {
  // The reference plane is painted every time; the label plane skips the
  // paints that change no label under their area.
  detail::StripPlane plane(false);
  db::Plane reference;
  Painter paint;
  int skipped = 0;
  for (int i = 0; i < 600; ++i) {
    // Re-painting a label already present is a no-op about half the time.
    const db::Rect r = i % 2 == 0 ? paint.rect() : db::Rect{0, 0, 20, 20};
    const tech::TileType label = i % 2 == 0 ? paint.next_label() : tech::TileType{detail::kSameNode};
    const std::vector<detail::StripTile> before = tiles_of(plane);
    plane.paint(r, detail::max_row(label));
    REQUIRE(reference.paint(r, detail::max_row(label), db::PaintMerge::none).ok());
    std::vector<detail::StripTile> want;
    reference.enumerate(db::whole_plane(), tech::TypeMask::all(), [&](const db::TileView& t) {
      want.push_back(detail::StripTile{t.area, t.type});
      return true;
    });
    const std::vector<detail::StripTile> got = tiles_of(plane);
    REQUIRE(same(got, want));
    REQUIRE(plane.tile_count() == plane.counted_tiles());
    if (same(got, before) && label != detail::kFree) {
      ++skipped;
    }
  }
  CHECK(skipped > 100);
}

TEST_CASE("the per-label paint rows are max(label, have), space erasing", BLOCKAGE_REQ) {
  for (tech::TileType label = 0; label <= detail::kBlocked; ++label) {
    const db::PaintRow& row = detail::max_row(label);
    for (std::size_t have = 0; have < row.size(); ++have) {
      const tech::TileType want =
          label == detail::kFree ? tech::TileType{detail::kFree} : std::max(label, static_cast<tech::TileType>(have));
      REQUIRE(row[have] == want);
    }
    CHECK(&detail::max_row(label) == &row);  // built once
  }
  const db::PaintRow& big = detail::max_row(300);
  CHECK(big[0] == 300);
  CHECK(big[255] == 300);
}
