// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Bounding boxes of the structural pass (see
// hefesto/tapeout/signoff/structure/table.hpp): reference transforms,
// array lattices and path outlines. Every result saturates to the int64
// range, so a crafted magnification or coordinate never overflows.
//
// Owner: STRUCT (openspec/changes/m13-tapeout-signoff design D3, D5).

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>

#include "hefesto/tapeout/signoff/structure/table.hpp"
#include "scan_internal.hpp"

namespace hefesto::tapeout::signoff::structure {

namespace {

constexpr double kMaxExact = 4.0e18;  // below 2^63, so the conversion back is safe

std::int64_t to_int(double v) {
  if (std::isnan(v)) {
    return 0;
  }
  if (v >= kMaxExact) {
    return std::numeric_limits<std::int64_t>::max();
  }
  if (v <= -kMaxExact) {
    return std::numeric_limits<std::int64_t>::min();
  }
  return static_cast<std::int64_t>(v);
}

void include(Box& box, Point p) {
  box.x1 = std::min(box.x1, p.x);
  box.y1 = std::min(box.y1, p.y);
  box.x2 = std::max(box.x2, p.x);
  box.y2 = std::max(box.y2, p.y);
}

Box box_of(Point p) {
  return Box{p.x, p.y, p.x, p.y};
}

/// The quarter turns of `angle` when it is a whole multiple of 90 degrees.
std::optional<int> quarter_turns(double angle) {
  if (!std::isfinite(angle)) {
    return std::nullopt;
  }
  const double turns = angle / 90.0;
  if (turns != std::floor(turns) || std::fabs(turns) > 1e15) {
    return std::nullopt;
  }
  const auto q = static_cast<std::int64_t>(turns) % 4;
  return static_cast<int>(q < 0 ? q + 4 : q);
}

/// The magnification when it is a positive integer that keeps int64 exact.
std::optional<std::int64_t> integral_mag(double mag) {
  if (!std::isfinite(mag) || mag != std::floor(mag) || mag < 1.0 || mag > 1e9) {
    return std::nullopt;
  }
  return static_cast<std::int64_t>(mag);
}

Point exact_point(Point p, const Transform& t, std::int64_t mag, int quarters) {
  const std::int64_t y0 = t.reflect_x ? sat_sub(0, p.y) : p.y;
  const std::int64_t x = sat_mul(static_cast<std::uint64_t>(mag), p.x);
  const std::int64_t y = sat_mul(static_cast<std::uint64_t>(mag), y0);
  Point r;
  switch (quarters) {
    case 1:
      r = Point{sat_sub(0, y), x};
      break;
    case 2:
      r = Point{sat_sub(0, x), sat_sub(0, y)};
      break;
    case 3:
      r = Point{y, sat_sub(0, x)};
      break;
    default:
      r = Point{x, y};
      break;
  }
  return sat_add(r, t.origin);
}

Box exact_box(const Box& b, const Transform& t, std::int64_t mag, int quarters) {
  const std::array<Point, 4> corners{Point{b.x1, b.y1}, Point{b.x2, b.y1}, Point{b.x2, b.y2}, Point{b.x1, b.y2}};
  Box out = box_of(exact_point(corners[0], t, mag, quarters));
  for (const Point& c : corners) {
    include(out, exact_point(c, t, mag, quarters));
  }
  return out;
}

Box general_box(const Box& b, const Transform& t) {
  const double radians = t.angle * std::numbers::pi / 180.0;
  const double cs = std::cos(radians);
  const double sn = std::sin(radians);
  const double m = std::isfinite(t.magnification) ? t.magnification : 1.0;
  double lo_x = std::numeric_limits<double>::infinity();
  double lo_y = lo_x;
  double hi_x = -lo_x;
  double hi_y = -lo_x;
  const std::array<std::array<double, 2>, 4> corners{{{static_cast<double>(b.x1), static_cast<double>(b.y1)},
                                                      {static_cast<double>(b.x2), static_cast<double>(b.y1)},
                                                      {static_cast<double>(b.x2), static_cast<double>(b.y2)},
                                                      {static_cast<double>(b.x1), static_cast<double>(b.y2)}}};
  for (const auto& c : corners) {
    const double x = m * c[0];
    const double y = m * (t.reflect_x ? -c[1] : c[1]);
    const double rx = x * cs - y * sn + static_cast<double>(t.origin.x);
    const double ry = x * sn + y * cs + static_cast<double>(t.origin.y);
    lo_x = std::min(lo_x, rx);
    lo_y = std::min(lo_y, ry);
    hi_x = std::max(hi_x, rx);
    hi_y = std::max(hi_y, ry);
  }
  return Box{to_int(std::floor(lo_x)), to_int(std::floor(lo_y)), to_int(std::ceil(hi_x)), to_int(std::ceil(hi_y))};
}

/// The rectangle of one Manhattan segment a -> b, extended by e0 before a
/// and e1 after b, widened by hw on both sides.
Box manhattan_segment(Point a, Point b, std::int64_t e0, std::int64_t e1, std::int64_t hw) {
  if (a.y == b.y) {
    const bool forward = b.x >= a.x;
    const std::int64_t start = forward ? sat_sub(a.x, e0) : sat_add(a.x, e0);
    const std::int64_t end = forward ? sat_add(b.x, e1) : sat_sub(b.x, e1);
    return Box{std::min(start, end), sat_sub(a.y, hw), std::max(start, end), sat_add(a.y, hw)};
  }
  const bool forward = b.y >= a.y;
  const std::int64_t start = forward ? sat_sub(a.y, e0) : sat_add(a.y, e0);
  const std::int64_t end = forward ? sat_add(b.y, e1) : sat_sub(b.y, e1);
  return Box{sat_sub(a.x, hw), std::min(start, end), sat_add(a.x, hw), std::max(start, end)};
}

Box general_segment(Point a, Point b, std::int64_t e0, std::int64_t e1, std::int64_t hw) {
  const double dx = static_cast<double>(b.x) - static_cast<double>(a.x);
  const double dy = static_cast<double>(b.y) - static_cast<double>(a.y);
  const double len = std::hypot(dx, dy);
  const double ux = dx / len;
  const double uy = dy / len;
  const auto h = static_cast<double>(hw);
  const double sx = static_cast<double>(a.x) - ux * static_cast<double>(e0);
  const double sy = static_cast<double>(a.y) - uy * static_cast<double>(e0);
  const double ex = static_cast<double>(b.x) + ux * static_cast<double>(e1);
  const double ey = static_cast<double>(b.y) + uy * static_cast<double>(e1);
  const double nx = -uy * h;
  const double ny = ux * h;
  const double lo_x = std::min({sx + nx, sx - nx, ex + nx, ex - nx});
  const double hi_x = std::max({sx + nx, sx - nx, ex + nx, ex - nx});
  const double lo_y = std::min({sy + ny, sy - ny, ey + ny, ey - ny});
  const double hi_y = std::max({sy + ny, sy - ny, ey + ny, ey - ny});
  return Box{to_int(std::floor(lo_x)), to_int(std::floor(lo_y)), to_int(std::ceil(hi_x)), to_int(std::ceil(hi_y))};
}

void merge(std::optional<Box>& into, const Box& b) {
  if (!into) {
    into = b;
    return;
  }
  include(*into, Point{b.x1, b.y1});
  include(*into, Point{b.x2, b.y2});
}

}  // namespace

Box transform_box(const Box& box, const Transform& transform) {
  const auto quarters = quarter_turns(transform.angle);
  const auto mag = integral_mag(transform.magnification);
  if (quarters && mag) {
    return exact_box(box, transform, *mag, *quarters);
  }
  return general_box(box, transform);
}

Box lattice_box(const Box& box, const Lattice& lattice) {
  const std::uint64_t c = lattice.columns > 0 ? lattice.columns - 1 : 0;
  const std::uint64_t r = lattice.rows > 0 ? lattice.rows - 1 : 0;
  const Point along_c{sat_mul(c, lattice.column_step.x), sat_mul(c, lattice.column_step.y)};
  const Point along_r{sat_mul(r, lattice.row_step.x), sat_mul(r, lattice.row_step.y)};
  Box out = box;
  for (const Point& shift : {along_c, along_r, sat_add(along_c, along_r)}) {
    include(out, sat_add(Point{box.x1, box.y1}, shift));
    include(out, sat_add(Point{box.x2, box.y2}, shift));
  }
  return out;
}

std::optional<Box> path_box(std::span<const Point> points, const PathShape& shape) {
  if (points.empty()) {
    return std::nullopt;
  }
  const std::int64_t hw = shape.half_width;
  std::optional<Box> out;
  const std::size_t last = points.size() - 1;
  for (std::size_t i = 0; i < last; ++i) {
    const Point a = points[i];
    const Point b = points[i + 1];
    if (a == b) {
      continue;
    }
    const std::int64_t e0 = i == 0 ? shape.begin_extension : hw;
    const std::int64_t e1 = i + 1 == last ? shape.end_extension : hw;
    const bool manhattan = a.x == b.x || a.y == b.y;
    merge(out, manhattan ? manhattan_segment(a, b, e0, e1, hw) : general_segment(a, b, e0, e1, hw));
  }
  if (!out) {
    // every point equal: a degenerate path, kept as its point widened by hw
    const Point p = points.front();
    out = Box{sat_sub(p.x, hw), sat_sub(p.y, hw), sat_add(p.x, hw), sat_add(p.y, hw)};
  }
  return out;
}

}  // namespace hefesto::tapeout::signoff::structure
