// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// sim::segment_sizes (probe.hpp; M9 R7, SIMLAYOUT): the width and thickness
// of `extresist` resistor segments, measured on the layout because the
// `.res.ext` overlay keeps no resistor geometry (simulation-ui-and-
// crossprobe "Data feed to 3D overlays").
//
// Owner: SIMPROBE.

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <vector>

#include "hefesto/db/transform.hpp"
#include "hefesto/extract/tech/style.hpp"
#include "hefesto/sim/probe/probe.hpp"
#include "hefesto/tech/technology.hpp"
#include "sim/probe/node_search.hpp"

namespace hefesto::sim {

namespace {

/// The overlap of [a0, a1) and [b0, b1) (0 when apart).
std::int64_t overlap(std::int64_t a0, std::int64_t a1, std::int64_t b0, std::int64_t b1) {
  return std::max<std::int64_t>(0, std::min(a1, b1) - std::max(a0, b0));
}

/// The gap between the closed span [a0, a1] and the half-open [b0, b1)
/// (0 when they meet).
std::int64_t gap(std::int64_t a0, std::int64_t a1, std::int64_t b0, std::int64_t b1) {
  return std::max<std::int64_t>({0, b0 - a1, a0 - b1 + 1});
}

/// A segment in root coordinates.
struct Span {
  db::Point a;
  db::Point b;
  bool east_west = true;
};

/// How well one tile carries a segment: the overlap along it, the gap
/// across it.
struct Fit {
  std::int64_t along = 0;
  std::int64_t across = 0;
  [[nodiscard]] bool better_than(const Fit& o) const { return along != o.along ? along > o.along : across < o.across; }
};

Fit fit_of(const Span& s, const db::Rect& r) {
  const std::int64_t x0 = std::min(s.a.x, s.b.x);
  const std::int64_t x1 = std::max(s.a.x, s.b.x);
  const std::int64_t y0 = std::min(s.a.y, s.b.y);
  const std::int64_t y1 = std::max(s.a.y, s.b.y);
  if (s.east_west) {
    return Fit{overlap(x0, x1, r.x0, r.x1), gap(y0, y1, r.y0, r.y1)};
  }
  return Fit{overlap(y0, y1, r.y0, r.y1), gap(x0, x1, r.x0, r.x1)};
}

bool conducts(const LayoutSelection& selection, tech::TileType type) {
  return type != tech::kSpace && !selection.naming.technology->is_contact(type) &&
         selection.naming.style->resist_class[type] >= 0;
}

/// The conductor of `span` among `tiles`; nullptr when none overlaps it.
const connect::NetTile* conductor(const LayoutSelection& selection, const std::vector<connect::NetTile>& tiles,
                                  const Span& span) {
  const connect::NetTile* best = nullptr;
  Fit best_fit;
  for (const connect::NetTile& t : tiles) {
    if (!conducts(selection, t.tile.type)) {
      continue;
    }
    const Fit fit = fit_of(span, t.tile.area);
    if (fit.along > 0 && (best == nullptr || fit.better_than(best_fit))) {
      best = &t;
      best_fit = fit;
    }
  }
  return best;
}

std::optional<db::Point> in_root(const db::CellDef& root, const LayoutPoint& p) {
  auto placed = place(root, p.use_path);
  if (!placed.ok()) {
    return std::nullopt;
  }
  return db::apply(placed.value().to_root, p.point);
}

SegmentSize size_of(const LayoutSelection& selection, const std::vector<connect::NetTile>& tiles,
                    const SegmentEnds& ends, double microns_per_unit) {
  const std::optional<db::Point> a = in_root(*selection.root, ends.a);
  const std::optional<db::Point> b = in_root(*selection.root, ends.b);
  if (!a || !b) {
    return {};
  }
  const std::int64_t dx = std::llabs(std::int64_t{a->x} - std::int64_t{b->x});
  const std::int64_t dy = std::llabs(std::int64_t{a->y} - std::int64_t{b->y});
  const connect::NetTile* t = conductor(selection, tiles, Span{*a, *b, dx >= dy});
  if (t == nullptr) {
    return {};
  }
  const db::Rect& r = t->tile.area;
  const std::int64_t across = dx >= dy ? std::int64_t{r.y1} - r.y0 : std::int64_t{r.x1} - r.x0;
  SegmentSize out;
  out.width_um = static_cast<double>(across) * microns_per_unit;
  const auto thickness = static_cast<double>(selection.naming.style->heights[t->tile.type].thickness);
  if (thickness > 0.0) {
    out.thickness_um = thickness * microns_per_unit;
  }
  return out;
}

}  // namespace

diag::Outcome<std::vector<SegmentSize>> segment_sizes(const LayoutSelection& selection,
                                                     const std::vector<SegmentEnds>& segments,
                                                     double microns_per_unit) {
  auto net = find_selected_net(selection);
  if (!net.ok()) {
    return net.error();
  }
  std::vector<SegmentSize> out;
  out.reserve(segments.size());
  for (const SegmentEnds& ends : segments) {
    out.push_back(size_of(selection, net.value().tiles, ends, microns_per_unit));
  }
  return out;
}

}  // namespace hefesto::sim
