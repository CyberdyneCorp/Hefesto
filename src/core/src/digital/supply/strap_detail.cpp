// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Straight strap geometry (digital/supply/strap_detail.hpp).
//
// Owner: PLACE (m10-digital-flow round 1, task 5.5).

#include "digital/supply/strap_detail.hpp"

#include <algorithm>

namespace hefesto::digital::supply_detail {

namespace {

struct Span {
  db::Coord lo = 0;
  db::Coord hi = 0;
};

/// [lo, hi] widened about its centre to at least `width`.
Span widened(db::Coord lo, db::Coord hi, db::Coord width) {
  const std::int64_t have = std::int64_t{hi} - lo;
  if (have >= width) {
    return {lo, hi};
  }
  const std::int64_t extra = width - have;
  const auto before = static_cast<db::Coord>(extra / 2);
  return {static_cast<db::Coord>(std::int64_t{lo} - before), static_cast<db::Coord>(hi + (extra - before))};
}

/// From the pin's edge on the side of `to` to `to`.
Span run_to(db::Coord lo, db::Coord hi, db::Coord to) {
  return to >= hi ? Span{hi, to} : Span{to, lo};
}

}  // namespace

StrapShape strap_shape(const db::Rect& pin, const db::Point& point, db::Coord min_width) {
  const bool within_x = point.x >= pin.x0 && point.x <= pin.x1;
  const bool within_y = point.y >= pin.y0 && point.y <= pin.y1;
  if (within_x && within_y) {
    return {std::nullopt, StrapRefusal::inside_pin};
  }
  if (within_x) {
    const Span across = widened(pin.x0, pin.x1, min_width);
    const Span along = run_to(pin.y0, pin.y1, point.y);
    return {db::Rect{across.lo, along.lo, across.hi, along.hi}, StrapRefusal::needs_bend};
  }
  if (within_y) {
    const Span across = widened(pin.y0, pin.y1, min_width);
    const Span along = run_to(pin.x0, pin.x1, point.x);
    return {db::Rect{along.lo, across.lo, along.hi, across.hi}, StrapRefusal::needs_bend};
  }
  return {std::nullopt, StrapRefusal::needs_bend};
}

}  // namespace hefesto::digital::supply_detail
