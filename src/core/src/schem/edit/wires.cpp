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
#include <limits>
#include <map>
#include <tuple>
#include <vector>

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

bool finite(const WireRecord& wire) noexcept {
  return std::isfinite(wire.p1.x) && std::isfinite(wire.p1.y) && std::isfinite(wire.p2.x) && std::isfinite(wire.p2.y);
}

bool by_xy(Point a, Point b) noexcept { return a.x != b.x ? a.x < b.x : a.y < b.y; }
bool by_yx(Point a, Point b) noexcept { return a.y != b.y ? a.y < b.y : a.x < b.x; }

// The candidate cut points of "Break wires", sorted both ways so the points
// on a wire are found by binary search: O(log n + k) for a horizontal or
// vertical wire with k points on its line, the points within its x range
// for an oblique one (as NETLIST's connectivity does).
class PointIndex {
 public:
  explicit PointIndex(std::vector<Point> points) {
    std::erase_if(points, [](Point p) { return !std::isfinite(p.x) || !std::isfinite(p.y); });
    std::sort(points.begin(), points.end(), by_xy);
    points.erase(std::unique(points.begin(), points.end()), points.end());
    by_y_ = points;
    std::sort(by_y_.begin(), by_y_.end(), by_yx);
    by_x_ = std::move(points);
  }

  // The points in the interior of `wire`, ordered from p1, each once.
  [[nodiscard]] std::vector<Point> interior(const WireRecord& wire) const {
    std::vector<Point> points;
    if (!finite(wire)) return points;
    const bool horizontal = wire.p1.y == wire.p2.y;
    const std::vector<Point>& sorted = horizontal ? by_y_ : by_x_;
    const auto less = horizontal ? by_yx : by_xy;
    const auto [lo, hi] = std::minmax(wire.p1, wire.p2, less);
    const bool oblique = !horizontal && wire.p1.x != wire.p2.x;
    const Point from = oblique ? Point{lo.x, -kInf} : lo;
    const Point to = oblique ? Point{hi.x, kInf} : hi;
    for (auto it = std::lower_bound(sorted.begin(), sorted.end(), from, less);
         it != sorted.end() && !less(to, *it); ++it) {
      if (in_interior(*it, wire)) points.push_back(*it);
    }
    std::sort(points.begin(), points.end(), [&](Point a, Point b) { return along(wire, a) < along(wire, b); });
    return points;
  }

 private:
  static constexpr double kInf = std::numeric_limits<double>::infinity();
  std::vector<Point> by_x_;
  std::vector<Point> by_y_;
};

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

// ---- Merging collinear wires ("Auto-trim") ----------------------------------
//
// Wires are grouped by the line they lie on and each group is swept in
// order along the line, so the cost is O(n log n) whatever the document.
// First the wires that overlap are joined; then, with the endpoints that
// are left, two wires that meet end to end are joined when no other wire
// ends there. The result does not depend on the order of the wires, and a
// trimmed document is left as it is.

// A run of joined wires on one line: `owner` is the earliest wire, which
// keeps its attributes and direction; `lo`/`hi` are the ends, `t_lo`/`t_hi`
// their positions along the line.
struct Run {
  std::size_t owner = 0;
  double t_lo = 0.0;
  double t_hi = 0.0;
  Point lo;
  Point hi;
};

// The line of a wire: horizontal (y), vertical (x) or oblique (slope and
// intercept, each an exactly rounded quotient, so the same for every wire
// of one line).
using LineKey = std::tuple<int, double, double>;

LineKey line_of(const WireRecord& wire) noexcept {
  const double dx = wire.p2.x - wire.p1.x;
  const double dy = wire.p2.y - wire.p1.y;
  if (dy == 0.0) return {0, wire.p1.y, 0.0};
  if (dx == 0.0) return {1, wire.p1.x, 0.0};
  return {2, dy / dx, (wire.p1.y * dx - wire.p1.x * dy) / dx};
}

double position(const LineKey& line, Point p) noexcept { return std::get<0>(line) == 1 ? p.y : p.x; }

Run run_of(const LineKey& line, const WireRecord& wire, std::size_t index) {
  const double t1 = position(line, wire.p1);
  const double t2 = position(line, wire.p2);
  return t1 <= t2 ? Run{index, t1, t2, wire.p1, wire.p2} : Run{index, t2, t1, wire.p2, wire.p1};
}

void join(Run& into, const Run& next) {
  into.owner = std::min(into.owner, next.owner);
  if (next.t_hi > into.t_hi) {
    into.t_hi = next.t_hi;
    into.hi = next.hi;
  }
}

// The runs of one line after joining the wires that overlap (sorted).
std::vector<Run> overlap_runs(std::vector<Run> wires) {
  std::sort(wires.begin(), wires.end(), [](const Run& a, const Run& b) { return a.t_lo < b.t_lo; });
  std::vector<Run> runs;
  for (const Run& wire : wires) {
    if (!runs.empty() && wire.t_lo < runs.back().t_hi) {
      join(runs.back(), wire);
    } else {
      runs.push_back(wire);
    }
  }
  return runs;
}

// How many wire ends are at each point.
class EndCount {
 public:
  void add(Point p) { ends_.push_back(p); }
  void seal() { std::sort(ends_.begin(), ends_.end(), by_xy); }
  [[nodiscard]] std::size_t at(Point p) const {
    const auto [first, last] = std::equal_range(ends_.begin(), ends_.end(), p, by_xy);
    return static_cast<std::size_t>(last - first);
  }

 private:
  std::vector<Point> ends_;
};

// The runs of one line after joining those that meet end to end at a point
// where no other wire ends.
std::vector<Run> end_to_end_runs(const std::vector<Run>& runs, const EndCount& ends) {
  std::vector<Run> out;
  for (const Run& run : runs) {
    if (!out.empty() && run.t_lo == out.back().t_hi && ends.at(run.lo) == 2) {
      join(out.back(), run);
    } else {
      out.push_back(run);
    }
  }
  return out;
}

// The owner of each run takes its ends (in its own direction); the other
// wires of the run are removed.
void apply_runs(Document& document, const std::vector<std::vector<Run>>& lines) {
  std::vector<bool> keep(document.wires.size(), false);
  for (std::size_t i = 0; i < document.wires.size(); ++i) {
    const WireRecord& wire = document.wires[i];
    keep[i] = wire.p1 == wire.p2 || !finite(wire);  // not on any line: left alone
  }
  for (const std::vector<Run>& runs : lines) {
    for (const Run& run : runs) {
      WireRecord& owner = document.wires[run.owner];
      const bool forward = run_of(line_of(owner), owner, run.owner).lo == owner.p1;
      owner.p1 = forward ? run.lo : run.hi;
      owner.p2 = forward ? run.hi : run.lo;
      keep[run.owner] = true;
    }
  }
  std::size_t next = 0;
  for (std::size_t i = 0; i < document.wires.size(); ++i) {
    if (!keep[i]) continue;
    if (next != i) document.wires[next] = std::move(document.wires[i]);
    ++next;
  }
  document.wires.resize(next);
}

void merge_collinear(Document& document) {
  std::map<LineKey, std::vector<Run>> by_line;
  EndCount ends;
  for (std::size_t i = 0; i < document.wires.size(); ++i) {
    const WireRecord& wire = document.wires[i];
    if (wire.p1 == wire.p2 || !finite(wire)) {
      ends.add(wire.p1);
      ends.add(wire.p2);
      continue;
    }
    const LineKey line = line_of(wire);
    by_line[line].push_back(run_of(line, wire, i));
  }
  std::vector<std::vector<Run>> lines;
  for (auto& [line, wires] : by_line) {
    lines.push_back(overlap_runs(std::move(wires)));
    for (const Run& run : lines.back()) {
      ends.add(run.lo);
      ends.add(run.hi);
    }
  }
  ends.seal();
  for (std::vector<Run>& runs : lines) runs = end_to_end_runs(runs, ends);
  apply_runs(document, lines);
}

}  // namespace

std::optional<std::size_t> cut_wire(Document& document, std::size_t index, Point p) {
  if (index >= document.wires.size() || !in_interior(p, document.wires[index])) return std::nullopt;
  return split_at(document, index, {p}).front();
}

std::vector<std::size_t> break_wires(Document& document, std::span<const std::size_t> wires,
                                     std::span<const Point> pins) {
  std::vector<Point> ends(pins.begin(), pins.end());
  for (const WireRecord& wire : document.wires) {
    ends.push_back(wire.p1);
    ends.push_back(wire.p2);
  }
  const PointIndex index(std::move(ends));
  std::vector<std::size_t> pieces;
  for (const std::size_t w : wires) {
    if (w >= document.wires.size()) continue;
    pieces.push_back(w);
    const std::vector<std::size_t> added = split_at(document, w, index.interior(document.wires[w]));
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
