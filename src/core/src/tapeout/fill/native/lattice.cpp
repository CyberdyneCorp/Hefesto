// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The site lattice of the native fill and the placement in one window
// (design D8; Q-TAPEOUT-52). Pure integer geometry.
//
// Owner: NATIVE.

#include <algorithm>
#include <cmath>

#include "hefesto/tapeout/fill/native/native.hpp"

namespace hefesto::tapeout::fill {

namespace {

constexpr std::int64_t kPpm = 1'000'000;

// Sites along an axis of `extent`: the cells `margin + i * pitch` that end
// inside it.
std::uint64_t axis_sites(std::int64_t extent, std::int64_t cell, std::int64_t pitch) {
  const std::int64_t first_end = (pitch - cell) / 2 + cell;
  return extent < first_end ? 0 : static_cast<std::uint64_t>((extent - first_end) / pitch) + 1;
}

// The first index i >= 0 with origin + i * pitch >= bound.
std::int64_t first_at(std::int64_t bound, std::int64_t origin, std::int64_t pitch) {
  const std::int64_t d = bound - origin;
  return d <= 0 ? 0 : (d + pitch - 1) / pitch;
}

}  // namespace

std::uint64_t SiteGrid::site_count(const db::Rect& region, db::Coord cell, db::Coord pitch) noexcept {
  // Two int32 extents: the product fits in 64 bits.
  return axis_sites(region.width(), cell, pitch) * axis_sites(region.height(), cell, pitch);
}

SiteGrid::SiteGrid(const db::Rect& region, db::Coord cell, db::Coord pitch)
    : x0_(std::int64_t{region.x0} + (pitch - cell) / 2), y0_(std::int64_t{region.y0} + (pitch - cell) / 2),
      cell_(cell), pitch_(pitch), nx_(axis_sites(region.width(), cell, pitch)),
      ny_(axis_sites(region.height(), cell, pitch)), states_(nx_ * ny_, State::free) {}

db::Rect SiteGrid::cell(std::size_t ix, std::size_t iy) const noexcept {
  const auto x = static_cast<db::Coord>(x0_ + static_cast<std::int64_t>(ix) * pitch_);
  const auto y = static_cast<db::Coord>(y0_ + static_cast<std::int64_t>(iy) * pitch_);
  return db::Rect{x, y, x + cell_, y + cell_};
}

std::vector<db::Rect> SiteGrid::placed_cells() const {
  std::vector<db::Rect> out;
  out.reserve(placed_);
  for (std::size_t iy = 0; iy < ny_; ++iy) {
    for (std::size_t ix = 0; ix < nx_; ++ix) {
      if (placed(ix, iy)) {
        out.push_back(cell(ix, iy));
      }
    }
  }
  return out;
}

SiteGrid::Range SiteGrid::overlapping(std::int64_t lo, std::int64_t hi, std::int64_t origin,
                                      std::size_t count) const {
  // cell start > lo - cell and cell start < hi
  const std::int64_t first = first_at(lo - cell_ + 1, origin, pitch_);
  const std::int64_t last = first_at(hi, origin, pitch_);
  const auto n = static_cast<std::int64_t>(count);
  return Range{static_cast<std::size_t>(std::min(first, n)), static_cast<std::size_t>(std::min(last, n))};
}

SiteGrid::Range SiteGrid::starting(std::int64_t lo, std::int64_t hi, std::int64_t origin, std::size_t count) const {
  const auto n = static_cast<std::int64_t>(count);
  return Range{static_cast<std::size_t>(std::min(first_at(lo, origin, pitch_), n)),
               static_cast<std::size_t>(std::min(first_at(hi, origin, pitch_), n))};
}

void SiteGrid::block(const db::Rect& rect, db::Coord spacing) {
  const std::int64_t s = spacing;
  const Range xs = overlapping(rect.x0 - s, rect.x1 + s, x0_, nx_);
  const Range ys = overlapping(rect.y0 - s, rect.y1 + s, y0_, ny_);
  if (xs.first >= xs.last) {
    return;
  }
  for (std::size_t iy = ys.first; iy < ys.last; ++iy) {
    const auto row = states_.begin() + static_cast<std::ptrdiff_t>(iy * nx_);
    std::fill(row + static_cast<std::ptrdiff_t>(xs.first), row + static_cast<std::ptrdiff_t>(xs.last),
              State::blocked);
  }
}

void SiteGrid::keep_on(const SiteGrid& base) {
  for (std::size_t iy = 0; iy < ny_; ++iy) {
    for (std::size_t ix = 0; ix < nx_; ++ix) {
      const bool there = ix < base.nx_ && iy < base.ny_ && base.placed(ix, iy);
      if (!there) {
        states_[iy * nx_ + ix] = State::blocked;
      }
    }
  }
}

std::int64_t SiteGrid::area_in(const db::Rect& window, std::size_t ix, std::size_t iy) const {
  const db::Rect c = cell(ix, iy);
  const std::int64_t w = std::int64_t{std::min(c.x1, window.x1)} - std::max(c.x0, window.x0);
  const std::int64_t h = std::int64_t{std::min(c.y1, window.y1)} - std::max(c.y0, window.y0);
  return w > 0 && h > 0 ? w * h : 0;
}

std::int64_t SiteGrid::placed_area(const db::Rect& window) const {
  const Range xs = overlapping(window.x0, window.x1, x0_, nx_);
  const Range ys = overlapping(window.y0, window.y1, y0_, ny_);
  std::int64_t area = 0;
  for (std::size_t iy = ys.first; iy < ys.last; ++iy) {
    for (std::size_t ix = xs.first; ix < xs.last; ++ix) {
      area += placed(ix, iy) ? area_in(window, ix, iy) : 0;
    }
  }
  return area;
}

std::int64_t SiteGrid::fill_window(const db::Rect& window, std::int64_t needed) {
  std::int64_t area = placed_area(window);
  const Range xs = starting(window.x0, window.x1, x0_, nx_);
  const Range ys = starting(window.y0, window.y1, y0_, ny_);
  for (std::size_t iy = ys.first; iy < ys.last && area < needed; ++iy) {
    for (std::size_t ix = xs.first; ix < xs.last && area < needed; ++ix) {
      State& state = states_[iy * nx_ + ix];
      if (state == State::free) {
        state = State::placed;
        ++placed_;
        area += area_in(window, ix, iy);
      }
    }
  }
  return area;
}

std::int64_t area_of(const db::Rect& window, double fraction) noexcept {
  const std::int64_t area = window.width() * window.height();
  const auto ppm = static_cast<std::int64_t>(std::llround(fraction * static_cast<double>(kPpm)));
  return area / kPpm * ppm + (area % kPpm * ppm + kPpm - 1) / kPpm;
}

WindowFill place_window(SiteGrid& sites, const db::Rect& window, double target, std::int64_t drawn) {
  const std::int64_t needed = area_of(window, target);
  const std::int64_t area = drawn + sites.fill_window(window, needed - drawn);
  return WindowFill{area, area >= needed};
}

}  // namespace hefesto::tapeout::fill
