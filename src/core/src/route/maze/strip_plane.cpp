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
    row[have] = std::max(paint, static_cast<tech::TileType>(have));
  }
  return row;
}

db::PaintRow bounds_row(tech::TileType paint) {
  db::PaintRow row{};
  for (std::size_t have = 0; have < row.size(); ++have) {
    row[have] = paint;
  }
  if (paint != kFree) {
    row[kInBounds] = kInBounds;
  }
  return row;
}

db::PaintRow erase_row() {
  db::PaintRow row{};
  row.fill(kFree);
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

void StripPlane::paint(const db::Rect& area, const db::PaintRow& row) {
  const db::Rect whole = db::whole_plane();
  const db::Rect clipped{std::max(area.x0, whole.x0), std::max(area.y0, whole.y0), std::min(area.x1, whole.x1),
                         std::min(area.y1, whole.y1)};
  if (clipped.is_null()) {
    return;
  }
  // The clipped area lies inside the usable plane, so paint cannot fail.
  (void)plane_.paint(stored(clipped), row, db::PaintMerge::none);
  changed_ = true;
}

StripTile StripPlane::at(db::Point p) const {
  return view(plane_.tile_at(stored(p)));
}

void StripPlane::enumerate(const db::Rect& area, const tech::TypeMask& types,
                           util::FunctionRef<bool(const StripTile&)> visit) const {
  plane_.enumerate(stored(area), types, [&](const db::TileView& t) { return visit(view(t)); });
}

namespace {

// The side of the stored (transposed) plane that is `side` in original
// coordinates: transposing swaps left with bottom and right with top.
db::Side stored_side(db::Side side, bool vertical) noexcept {
  if (!vertical) {
    return side;
  }
  switch (side) {
    case db::Side::left:
      return db::Side::bottom;
    case db::Side::right:
      return db::Side::top;
    case db::Side::bottom:
      return db::Side::left;
    case db::Side::top:
      return db::Side::right;
  }
  return side;
}

}  // namespace

void StripPlane::neighbors(db::Point inside, db::Side side, std::vector<StripTile>& out) const {
  out.clear();
  const db::TileView t = plane_.tile_at(stored(inside));
  const db::Side s = stored_side(side, vertical_);
  const bool along_x = s == db::Side::bottom || s == db::Side::top;
  const db::Coord lo = along_x ? t.area.x0 : t.area.y0;
  const db::Coord hi = along_x ? t.area.x1 : t.area.y1;
  std::vector<db::TileView> found;
  plane_.neighbors(t, s, lo, hi, found);
  out.reserve(found.size());
  for (const db::TileView& n : found) {
    out.push_back(view(n));
  }
}

db::Rect StripPlane::bounding_box() const {
  const db::Rect b = plane_.bounding_box();
  return b.is_null() ? b : stored(b);
}

}  // namespace hefesto::route::maze::detail
