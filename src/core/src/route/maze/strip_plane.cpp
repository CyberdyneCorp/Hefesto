// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Label planes of the maze engine (see strip_plane.hpp).
//
// Owner: MZ.

#include "route/maze/strip_plane.hpp"

#include <algorithm>
#include <array>

namespace hefesto::route::maze::detail {

namespace {

constexpr db::PaintRow make_max_row(tech::TileType paint) {
  db::PaintRow row{};
  for (std::size_t have = 0; have < row.size(); ++have) {
    row[have] = paint == kFree ? paint : std::max(paint, static_cast<tech::TileType>(have));
  }
  return row;
}

// The labels of every label plane are below this (kBlocked is the highest).
constexpr std::size_t kLabelRows = 16;

// Built at compile time: a route that paints one label costs no table.
constexpr std::array<db::PaintRow, kLabelRows> kRows = [] {
  std::array<db::PaintRow, kLabelRows> rows{};
  for (std::size_t label = 0; label < kLabelRows; ++label) {
    rows[label] = make_max_row(static_cast<tech::TileType>(label));
  }
  return rows;
}();

}  // namespace

const db::PaintRow& max_row(tech::TileType paint) {
  if (paint < kLabelRows) {
    return kRows[paint];
  }
  thread_local db::PaintRow other{};  // not a label: built on each call
  other = make_max_row(paint);
  return other;
}

db::PaintRow bounds_row(tech::TileType paint) {
  db::PaintRow row{};
  row.fill(paint);
  if (paint != kFree) {
    row[kInBounds] = kInBounds;
  }
  return row;
}

namespace {

// Whether `t` and `area` share interior (both non-empty).
bool overlaps(const db::Rect& t, const db::Rect& area) noexcept {
  return t.x0 < area.x1 && area.x0 < t.x1 && t.y0 < area.y1 && area.y0 < t.y1;
}

}  // namespace

// The tiles overlapping `stored_area` grown by one unit: every tile a
// paint of `stored_area` splits, merges or creates touches the area, so
// the count before and after a paint differ by the paint's change.
std::size_t StripPlane::tiles_near(const db::Rect& stored_area) const {
  std::size_t n = 0;
  plane_.enumerate(db::expand(stored_area, 1), tech::TypeMask::all(), [&](const db::TileView&) {
    ++n;
    return true;
  });
  visited_ += n;
  return n;
}

void StripPlane::paint(const db::Rect& area, const db::PaintRow& row) {
  const db::Rect clipped = clip(area, db::whole_plane());
  if (clipped.is_null()) {
    return;
  }
  const db::Rect s = stored(clipped);
  // One pass counts the tiles near the area and finds whether the paint
  // changes any type under it.
  std::size_t before = 0;
  bool changes = false;
  plane_.enumerate(db::expand(s, 1), tech::TypeMask::all(), [&](const db::TileView& t) {
    ++before;
    changes = changes || (row[t.type] != t.type && overlaps(t.area, s));
    return true;
  });
  visited_ += before;
  if (!changes) {
    return;  // same geometry, so the same tiles
  }
  // The clipped area lies inside the usable plane, so paint cannot fail.
  (void)plane_.paint(s, row, db::PaintMerge::none);
  recent_.clear();
  tiles_ = tiles_ + tiles_near(s) - before;
}

namespace {

// Magic's four boundary tiles (TiNewPlane), in stored coordinates.
db::TileView boundary_tile(db::Point s) noexcept {
  db::TileView t;
  t.type = kBoundary;
  if (s.x < db::kPlaneMin) {
    t.area = db::Rect{db::kMinusInfinity, db::kMinusInfinity, db::kPlaneMin, db::kInfinity};
  } else if (s.x >= db::kInfinity) {
    t.area = db::Rect{db::kInfinity, db::kMinusInfinity, db::kInfinity + 1, db::kInfinity};
  } else if (s.y >= db::kInfinity) {
    t.area = db::Rect{db::kMinusInfinity, db::kInfinity, db::kInfinity, db::kInfinity + 1};
  } else {
    t.area = db::Rect{db::kMinusInfinity, db::kMinusInfinity, db::kInfinity, db::kPlaneMin};
  }
  return t;
}

}  // namespace

StripTile StripPlane::locate(db::Point s) const {
  if (s.x < db::kPlaneMin || s.x >= db::kInfinity || s.y < db::kPlaneMin || s.y >= db::kInfinity) {
    return view(boundary_tile(s));
  }
  // The strip [kPlaneMax, kInfinity) belongs to the tiles along the plane
  // edge; nothing is ever painted there.
  s.x = std::min(s.x, db::kPlaneMax - 1);
  s.y = std::min(s.y, db::kPlaneMax - 1);
  return view(recent_.remember(plane_.tile_at(s, recent_.latest())));
}

void StripPlane::enumerate(const db::Rect& area, const tech::TypeMask& types,
                           util::FunctionRef<bool(const StripTile&)> visit) const {
  plane_.enumerate(stored(area), types, [&](const db::TileView& t) { return visit(view(t)); });
}

db::Rect StripPlane::bounding_box() const {
  const db::Rect b = plane_.bounding_box();
  return b.is_null() ? b : stored(b);
}

}  // namespace hefesto::route::maze::detail
