// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// db::Plane: the public face of the corner-stitched tile plane
// (layout-geometry-model). The algorithms live in tile_plane.cpp,
// paint_plane.cpp, nm_split.cpp and nm_paint.cpp (ported from Magic).

#include "hefesto/db/plane.hpp"

#include <algorithm>
#include <string>

#include "db/tile_plane.hpp"
#include "hefesto/db/diag_codes.hpp"

namespace hefesto::db {

namespace {

diag::Status check_area(const Rect& area) {
  if (area.is_null() || in_usable_plane(area)) {
    return diag::Done{};
  }
  return diag::make(codes::kGeometryOutsidePlane,
                    "rectangle (" + std::to_string(area.x0) + "," + std::to_string(area.y0) + ")-(" +
                        std::to_string(area.x1) + "," + std::to_string(area.y1) +
                        ") lies outside the usable plane (-1073741818..1073741818)");
}

detail::Body exact_of(Diagonal diagonal, bool right_side) noexcept {
  return detail::kDiagonalBit | (diagonal == Diagonal::nw_se ? detail::kDirectionBit : 0U) |
         (right_side ? detail::kSideBit : 0U);
}

}  // namespace

TileView detail::view_of(const detail::Tile* t, detail::Body dinfo) {
  TileView v;
  v.area = detail::tile_rect(t);
  v.tile = t;
  if (!detail::is_split(t->body)) {
    v.type = static_cast<tech::TileType>(t->body);
    return v;
  }
  v.split = true;
  v.diagonal = detail::direction(t->body) != 0 ? Diagonal::nw_se : Diagonal::ne_sw;
  v.right_side = (dinfo & detail::kSideBit) != 0;
  v.left_type = static_cast<tech::TileType>(detail::left_type(t->body));
  v.right_type = static_cast<tech::TileType>(detail::right_type(t->body));
  v.type = v.right_side ? v.right_type : v.left_type;
  return v;
}

namespace {

/// The search area clamped to the plane: the boundary tiles have no
/// neighbours beyond them, so an area out to +-kInfinity must stop there.
Rect clamp_to_plane(const Rect& area) noexcept {
  const Rect plane = whole_plane();
  return Rect{std::max(area.x0, plane.x0), std::max(area.y0, plane.y0), std::min(area.x1, plane.x1),
              std::min(area.y1, plane.y1)};
}

void merge_after_paint(detail::TilePlane& tiles, const Rect& area, PaintMerge merge) {
  if (merge == PaintMerge::split_tiles && !(area == whole_plane())) {
    // One unit around the area, but never into the boundary tiles.
    detail::merge_nm_tiles(tiles, clamp_to_plane(expand(area, 1)));
  }
  tiles.end_operation();
}

}  // namespace

Plane::Plane() : impl_(std::make_unique<Impl>()) {}
Plane::~Plane() = default;
Plane::Plane(Plane&&) noexcept = default;
Plane& Plane::operator=(Plane&&) noexcept = default;

Plane Plane::clone() const {
  Plane copy;
  copy.impl_->tiles.copy_from(impl_->tiles);
  return copy;
}

diag::Status Plane::paint(const Rect& area, const PaintRow& row, PaintMerge merge) {
  if (auto status = check_area(area); !status.ok() || area.is_null()) {
    return status;
  }
  detail::paint_plane(impl_->tiles, area, row);
  merge_after_paint(impl_->tiles, area, merge);
  return diag::Done{};
}

diag::Status Plane::paint_triangle(const Rect& area, Diagonal diagonal, bool right_side, const PaintRow& row,
                                   bool magic_compat, bool* off_grid, PaintMerge merge, NMBudget* budget) {
  if (auto status = check_area(area); !status.ok() || area.is_null()) {
    return status;
  }
  NMBudget own;
  const bool filled = detail::nm_paint_plane(impl_->tiles, exact_of(diagonal, right_side), area, row, magic_compat,
                                             budget != nullptr ? *budget : own);
  if (off_grid != nullptr) {
    *off_grid = filled;
  }
  merge_after_paint(impl_->tiles, area, merge);
  return diag::Done{};
}

void Plane::merge_split_tiles(const Rect& area) {
  const Rect clamped = clamp_to_plane(area);
  if (clamped.x0 >= clamped.x1 || clamped.y0 >= clamped.y1) {
    return;  // a null, inverted or zero-extent area holds no tile to merge
  }
  detail::merge_nm_tiles(impl_->tiles, clamped);
  impl_->tiles.end_operation();
}

void Plane::record_splits(std::vector<SplitEdit>* log) noexcept {
  impl_->tiles.set_split_log(log);
}

bool Plane::enumerate(const Rect& unclamped, const tech::TypeMask& types, TileVisitorRef visit) const {
  const Rect area = clamp_to_plane(unclamped);
  if (area.x0 > area.x1 || area.y0 > area.y1) {
    return true;
  }
  return !detail::search_area(impl_->tiles, area, types,
                              [&](detail::Tile* t, detail::Body dinfo) { return !visit(detail::view_of(t, dinfo)); });
}

bool Plane::enumerate_triangle(const Rect& unclamped, Diagonal diagonal, bool right_side, const tech::TypeMask& types,
                               TileVisitorRef visit) const {
  const Rect area = clamp_to_plane(unclamped);
  if (area.x0 > area.x1 || area.y0 > area.y1) {
    return true;
  }
  return !detail::search_nm_area(impl_->tiles, exact_of(diagonal, right_side), area, types,
                                 [&](detail::Tile* t, detail::Body dinfo) { return !visit(detail::view_of(t, dinfo)); });
}

namespace {

detail::Tile* start_tile(const TileView* near, const detail::TilePlane& tiles) noexcept {
  // The plane's tiles are mutable stitch records; the walks only read them.
  return near != nullptr && near->tile != nullptr
             ? const_cast<detail::Tile*>(static_cast<const detail::Tile*>(near->tile))  // NOLINT
             : tiles.hint();
}

/// How enumerate() over `rect` reports `t` first; false when it skips it
/// (a split tile with `rect` beyond its diagonal on both sides).
bool first_view(detail::Tile* t, const Rect& rect, TileView& out) {
  detail::Body dinfo = 0;
  if (detail::is_split(t->body) && !detail::first_split_side(t, rect, dinfo)) {
    return false;
  }
  out = detail::view_of(t, dinfo);
  return true;
}

/// The one-unit strip beyond side `side` of `r` over [lo, hi).
Rect side_strip(const Rect& r, Side side, Coord lo, Coord hi) noexcept {
  switch (side) {
    case Side::left:
      return Rect{r.x0 - 1, lo, r.x0, hi};
    case Side::right:
      return Rect{r.x1, lo, r.x1 + 1, hi};
    case Side::bottom:
      return Rect{lo, r.y0 - 1, hi, r.y0};
    case Side::top:
      break;
  }
  return Rect{lo, r.y1, hi, r.y1 + 1};
}

bool vertical_side(Side side) noexcept { return side == Side::left || side == Side::right; }

/// One side's stitch walk (Magic's BL/RT, TR/LB, LB/TR, RT/BL loops): where
/// it starts (the tile beyond the side at one end of the strip), the stitch
/// to the next tile, whether that tile still borders the strip, and whether
/// it runs against the requested order (increasing y or x). The steps are
/// compile-time per side: the region floods call this for every tile side.
template <Side S>
struct SideWalk;

template <>
struct SideWalk<Side::left> {  // BL, then RT upwards
  static Point start(const Rect& s) noexcept { return {s.x0, s.y0}; }
  static detail::Tile* corner(const detail::Tile* t, const Rect& s) noexcept {
    return s.x1 == detail::left(t) && s.y0 == detail::bottom(t) ? t->bl : nullptr;
  }
  static detail::Tile* next(const detail::Tile* t) noexcept { return t->rt; }
  static bool within(const detail::Tile* t, const Rect& s) noexcept { return detail::bottom(t) < s.y1; }
  static constexpr bool kBackwards = false;
};

template <>
struct SideWalk<Side::right> {  // TR, then LB downwards
  static Point start(const Rect& s) noexcept { return {s.x0, s.y1 - 1}; }
  static detail::Tile* corner(const detail::Tile* t, const Rect& s) noexcept {
    return s.x0 == detail::right(t) && s.y1 == detail::top(t) ? t->tr : nullptr;
  }
  static detail::Tile* next(const detail::Tile* t) noexcept { return t->lb; }
  static bool within(const detail::Tile* t, const Rect& s) noexcept { return detail::top(t) > s.y0; }
  static constexpr bool kBackwards = true;
};

template <>
struct SideWalk<Side::bottom> {  // LB, then TR rightwards
  static Point start(const Rect& s) noexcept { return {s.x0, s.y0}; }
  static detail::Tile* corner(const detail::Tile* t, const Rect& s) noexcept {
    return s.y1 == detail::bottom(t) && s.x0 == detail::left(t) ? t->lb : nullptr;
  }
  static detail::Tile* next(const detail::Tile* t) noexcept { return t->tr; }
  static bool within(const detail::Tile* t, const Rect& s) noexcept { return detail::left(t) < s.x1; }
  static constexpr bool kBackwards = false;
};

template <>
struct SideWalk<Side::top> {  // RT, then BL leftwards
  static Point start(const Rect& s) noexcept { return {s.x1 - 1, s.y0}; }
  static detail::Tile* corner(const detail::Tile* t, const Rect& s) noexcept {
    return s.y0 == detail::top(t) && s.x1 == detail::right(t) ? t->rt : nullptr;
  }
  static detail::Tile* next(const detail::Tile* t) noexcept { return t->bl; }
  static bool within(const detail::Tile* t, const Rect& s) noexcept { return detail::right(t) > s.x0; }
  static constexpr bool kBackwards = true;
};

template <Side S>
void walk_side(detail::Tile* tile, const Rect& strip, std::vector<TileView>& out) {
  using Walk = SideWalk<S>;
  // A strip that starts at the tile's corner starts at its corner stitch.
  // Both coordinates are checked against the tile itself, so a view whose
  // area is not the tile's whole rectangle falls back to the point search.
  detail::Tile* first = Walk::corner(tile, strip);
  if (first == nullptr) {
    first = detail::goto_point(tile, Walk::start(strip));
  }
  TileView v;
  for (detail::Tile* t = first; Walk::within(t, strip); t = Walk::next(t)) {
    if (!detail::is_split(t->body)) {
      out.push_back(detail::view_of(t, 0));  // the common case, without the split-side search
    } else if (first_view(t, strip, v)) {
      out.push_back(v);
    }
  }
  if constexpr (Walk::kBackwards) {
    std::reverse(out.begin(), out.end());
  }
}

void walk_side(detail::Tile* tile, Side side, const Rect& strip, std::vector<TileView>& out) {
  switch (side) {
    case Side::left:
      walk_side<Side::left>(tile, strip, out);
      return;
    case Side::right:
      walk_side<Side::right>(tile, strip, out);
      return;
    case Side::bottom:
      walk_side<Side::bottom>(tile, strip, out);
      return;
    case Side::top:
      walk_side<Side::top>(tile, strip, out);
      return;
  }
}

}  // namespace

TileView Plane::tile_at(Point p, const TileView* near) const {
  const Rect square{p.x, p.y, p.x + 1, p.y + 1};
  TileView found;
  if (in_usable_plane(square)) {
    detail::Tile* t = detail::goto_point(start_tile(near, impl_->tiles), p);
    if (!detail::is_split(t->body)) {
      return detail::view_of(t, 0);
    }
    if (first_view(t, square, found)) {
      return found;
    }
  }
  enumerate(square, tech::TypeMask::all(), [&](const TileView& t) {
    found = t;
    return false;
  });
  return found;
}

void Plane::neighbors(const TileView& t, Side side, Coord lo, Coord hi, std::vector<TileView>& out) const {
  out.clear();
  if (lo >= hi) {
    return;
  }
  const Rect strip = side_strip(t.area, side, lo, hi);
  const bool within_side = vertical_side(side) ? t.area.y0 <= lo && hi <= t.area.y1 : t.area.x0 <= lo && hi <= t.area.x1;
  if (t.tile != nullptr && within_side && in_usable_plane(strip)) {
    walk_side(start_tile(&t, impl_->tiles), side, strip, out);
    return;
  }
  // The same tiles by an area search of the strip (no stitch start).
  enumerate(strip, tech::TypeMask::all(), [&](const TileView& n) {
    if (out.empty() || !(out.back().area == n.area)) {
      out.push_back(n);
    }
    return true;
  });
  const auto key = [&](const TileView& n) { return vertical_side(side) ? n.area.y0 : n.area.x0; };
  std::sort(out.begin(), out.end(), [&](const TileView& a, const TileView& b) { return key(a) < key(b); });
  out.erase(std::unique(out.begin(), out.end(), [](const TileView& a, const TileView& b) { return a.area == b.area; }),
            out.end());
}

tech::TileType Plane::type_at(Point p) const {
  const detail::Tile* t = detail::goto_point(impl_->tiles.hint(), p);
  if (!detail::is_split(t->body)) {
    return static_cast<tech::TileType>(t->body);
  }
  // Twice the center of the unit square, compared against the diagonal.
  const Rect r = detail::tile_rect(t);
  const std::int64_t cx = 2 * (std::int64_t{p.x} - r.x0) + 1;
  const std::int64_t cy = 2 * (std::int64_t{p.y} - r.y0) + 1;
  const std::int64_t w = r.width();
  const std::int64_t h = r.height();
  const bool nw_se = detail::direction(t->body) != 0;
  // Left part: above `/` (cy*w > cx*h) or below `\` (cy*w < (2w-cx)*h).
  const bool on_left = nw_se ? cy * w < (2 * w - cx) * h : cy * w > cx * h;
  return static_cast<tech::TileType>(on_left ? detail::left_type(t->body) : detail::right_type(t->body));
}

Rect Plane::bounding_box() const {
  Rect box;
  impl_->tiles.for_each_tile([&](const detail::Tile* t) {
    if (detail::left_type(t->body) != tech::kSpace || detail::right_type(t->body) != tech::kSpace) {
      box = include(box, detail::tile_rect(t));
    }
  });
  return box;
}

bool Plane::empty() const {
  return bounding_box().is_null();
}

std::size_t Plane::tile_count() const {
  std::size_t n = 0;
  impl_->tiles.for_each_tile([&](const detail::Tile*) { ++n; });
  return n;
}

namespace {

detail::Tile* tile_of(const TileView& t) noexcept {
  // The plane's tiles are mutable records; the slot is run-scoped scratch.
  return const_cast<detail::Tile*>(static_cast<const detail::Tile*>(t.tile));  // NOLINT
}

}  // namespace

std::uintptr_t Plane::client(const TileView& t) const noexcept {
  return t.tile != nullptr ? tile_of(t)->client : kClientDefault;
}

void Plane::set_client(const TileView& t, std::uintptr_t value) const noexcept {
  if (t.tile != nullptr) {
    tile_of(t)->client = value;
  }
}

void Plane::reset_clients(const Rect& unclamped, std::uintptr_t value) const noexcept {
  const Rect area = clamp_to_plane(unclamped);
  if (area.x0 >= area.x1 || area.y0 >= area.y1) {
    return;
  }
  detail::Tile* tile = detail::area_first(impl_->tiles, area);
  while (tile != nullptr) {
    tile->client = value;
    tile = detail::area_next(tile, area, std::min(detail::top(tile), area.y1));
  }
}

}  // namespace hefesto::db
