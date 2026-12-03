// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Label planes of the maze engine (see strip_plane.hpp).
//
// Owner: MZ.

#include "route/maze/strip_plane.hpp"

#include <algorithm>

namespace hefesto::route::maze::detail {

db::PaintRow max_row(tech::TileType paint) {
  db::PaintRow row{};
  for (std::size_t have = 0; have < row.size(); ++have) {
    row[have] = paint == kFree ? paint : std::max(paint, static_cast<tech::TileType>(have));
  }
  return row;
}

db::PaintRow bounds_row(tech::TileType paint) {
  db::PaintRow row{};
  row.fill(paint);
  if (paint != kFree) {
    row[kInBounds] = kInBounds;
  }
  return row;
}

db::Rect StripPlane::stored(const db::Rect& r) const noexcept {
  return vertical_ ? db::Rect{r.y0, r.x0, r.y1, r.x1} : r;
}

db::Point StripPlane::stored(db::Point p) const noexcept {
  return vertical_ ? db::Point{p.y, p.x} : p;
}

StripTile StripPlane::view(const db::TileView& t) const noexcept {
  return StripTile{stored(t.area), t.type};
}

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
  const std::size_t before = tiles_near(s);
  // The clipped area lies inside the usable plane, so paint cannot fail.
  (void)plane_.paint(s, row, db::PaintMerge::none);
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

StripTile StripPlane::at(db::Point p) const {
  db::Point s = stored(p);
  if (s.x < db::kPlaneMin || s.x >= db::kInfinity || s.y < db::kPlaneMin || s.y >= db::kInfinity) {
    return view(boundary_tile(s));
  }
  // The strip [kPlaneMax, kInfinity) belongs to the tiles along the plane
  // edge; nothing is ever painted there.
  s.x = std::min(s.x, db::kPlaneMax - 1);
  s.y = std::min(s.y, db::kPlaneMax - 1);
  return view(plane_.tile_at(s));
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
