// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Wire routes and junction dots (wires.hpp; capability schematic-editing
// "Wires"). Points touch by NETLIST's "Connection geometry" (touches()).
//
// Owner: EDIT.

#include "hefesto/schem/edit/wires.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "hefesto/schem/net/connectivity.hpp"

namespace hefesto::schem {

namespace {

int junction_weight(Point p, const WireRecord& other) noexcept {
  if (p == other.p1 || p == other.p2) return 1;
  return touches(p, other.p1, other.p2) ? 2 : 0;
}

bool is_junction(const Document& document, std::size_t self, Point p) noexcept {
  int count = 0;
  for (std::size_t j = 0; j < document.wires.size() && count <= 1; ++j) {
    if (j != self) count += junction_weight(p, document.wires[j]);
  }
  return count > 1;
}

bool in_interior(Point p, const WireRecord& wire) noexcept {
  return p != wire.p1 && p != wire.p2 && touches(p, wire.p1, wire.p2);
}

// The position of `p` along `wire` (p1 at 0), for ordering points on it.
double along(const WireRecord& wire, Point p) noexcept {
  return (p.x - wire.p1.x) * (wire.p2.x - wire.p1.x) + (p.y - wire.p1.y) * (wire.p2.y - wire.p1.y);
}

// The points of `candidates` in the interior of `wire`, ordered from p1,
// each once.
std::vector<Point> cut_points(const WireRecord& wire, std::span<const Point> candidates) {
  std::vector<Point> points;
  for (const Point p : candidates) {
    if (in_interior(p, wire)) points.push_back(p);
  }
  std::sort(points.begin(), points.end(),
            [&](Point a, Point b) { return along(wire, a) < along(wire, b); });
  points.erase(std::unique(points.begin(), points.end()), points.end());
  return points;
}

// Splits wire `index` at `points` (ordered, interior); returns the indices
// of the appended pieces.
std::vector<std::size_t> split_at(Document& document, std::size_t index, const std::vector<Point>& points) {
  std::vector<std::size_t> added;
  if (points.empty()) return added;
  const WireRecord whole = document.wires[index];
  document.wires[index].p2 = points.front();
  for (std::size_t k = 0; k < points.size(); ++k) {
    const Point end = k + 1 < points.size() ? points[k + 1] : whole.p2;
    document.wires.push_back({points[k], end, whole.props});
    added.push_back(document.wires.size() - 1);
  }
  return added;
}

double cross(Point o, Point a, Point b) noexcept {
  return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
}

bool collinear(const WireRecord& a, const WireRecord& b) noexcept {
  return a.p1 != a.p2 && cross(a.p1, a.p2, b.p1) == 0.0 && cross(a.p1, a.p2, b.p2) == 0.0;
}

bool ends_at(const Document& document, Point p, std::size_t skip_a, std::size_t skip_b) noexcept {
  for (std::size_t k = 0; k < document.wires.size(); ++k) {
    if (k == skip_a || k == skip_b) continue;
    if (document.wires[k].p1 == p || document.wires[k].p2 == p) return true;
  }
  return false;
}

// Merges wire `j` into wire `i` when they are collinear and overlap, or
// touch end to end where no other wire ends; true when merged (`j` is then
// still in the list, for the caller to remove).
bool merge_into(Document& document, std::size_t i, std::size_t j) {
  WireRecord& a = document.wires[i];
  const WireRecord& b = document.wires[j];
  if (!collinear(a, b)) return false;
  const double b1 = along(a, b.p1);
  const double b2 = along(a, b.p2);
  const double lo = std::max(0.0, std::min(b1, b2));
  const double hi = std::min(along(a, a.p2), std::max(b1, b2));
  if (lo > hi) return false;
  if (lo == hi) {
    const Point shared = lo == 0.0 ? a.p1 : a.p2;
    if (ends_at(document, shared, i, j)) return false;
  }
  const Point first = std::min(b1, b2) < 0.0 ? (b1 < b2 ? b.p1 : b.p2) : a.p1;
  const Point last = std::max(b1, b2) > along(a, a.p2) ? (b1 > b2 ? b.p1 : b.p2) : a.p2;
  a.p1 = first;
  a.p2 = last;
  return true;
}

void merge_collinear(Document& document) {
  for (std::size_t i = 0; i < document.wires.size(); ++i) {
    for (std::size_t j = i + 1; j < document.wires.size(); ++j) {
      if (!merge_into(document, i, j)) continue;
      document.wires.erase(document.wires.begin() + static_cast<std::ptrdiff_t>(j));
      j = i;  // the grown wire may now reach earlier ones
    }
  }
}

}  // namespace

std::optional<std::size_t> cut_wire(Document& document, std::size_t index, Point p) {
  if (index >= document.wires.size() || !in_interior(p, document.wires[index])) return std::nullopt;
  return split_at(document, index, {p}).front();
}

std::vector<std::size_t> break_wires(Document& document, std::span<const std::size_t> wires,
                                     std::span<const Point> pins) {
  std::vector<Point> ends;
  for (const WireRecord& wire : document.wires) {
    ends.push_back(wire.p1);
    ends.push_back(wire.p2);
  }
  ends.insert(ends.end(), pins.begin(), pins.end());
  std::vector<std::size_t> pieces;
  for (const std::size_t index : wires) {
    if (index >= document.wires.size()) continue;
    pieces.push_back(index);
    const std::vector<std::size_t> added = split_at(document, index, cut_points(document.wires[index], ends));
    pieces.insert(pieces.end(), added.begin(), added.end());
  }
  std::sort(pieces.begin(), pieces.end());
  return pieces;
}

void trim_wires(Document& document) {
  merge_collinear(document);
  std::vector<std::size_t> all(document.wires.size());
  for (std::size_t i = 0; i < all.size(); ++i) all[i] = i;
  (void)break_wires(document, all, {});
}

std::vector<WireSegment> route_wire(Point from, Point to, WireRoute route) {
  if (from == to) return {};
  if (route == WireRoute::oblique || from.x == to.x || from.y == to.y) return {{from, to}};
  const Point corner = route == WireRoute::horizontal_first ? Point{to.x, from.y} : Point{from.x, to.y};
  return {{from, corner}, {corner, to}};
}

WireRoute next_route(WireRoute route) noexcept {
  switch (route) {
    case WireRoute::horizontal_first:
      return WireRoute::vertical_first;
    case WireRoute::vertical_first:
      return WireRoute::oblique;
    default:
      return WireRoute::horizontal_first;
  }
}

WireRoute orthogonal_route(Point from, Point pointer) noexcept {
  return std::fabs(pointer.x - from.x) >= std::fabs(pointer.y - from.y) ? WireRoute::horizontal_first
                                                                        : WireRoute::vertical_first;
}

std::vector<Point> junction_points(const Document& document) {
  std::vector<Point> points;
  for (std::size_t i = 0; i < document.wires.size(); ++i) {
    for (const Point p : {document.wires[i].p1, document.wires[i].p2}) {
      if (std::find(points.begin(), points.end(), p) == points.end() && is_junction(document, i, p)) {
        points.push_back(p);
      }
    }
  }
  return points;
}

}  // namespace hefesto::schem
