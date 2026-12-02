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
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <set>
#include <tuple>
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

/// The closed extent [lo, hi] of a span or of the grid on one axis.
struct Extent {
  std::int64_t lo = 0;
  std::int64_t hi = 0;
};

/// M9 R7 fix pass: a uniform grid over the net's conducting tiles, so a
/// segment's conductor is searched among the tiles that meet the segment's
/// bounding box instead of every tile of the net (a scan per segment made
/// a resistance-extracted net of N tiles cost N^2). Cells are stored flat
/// (CSR); each tile is listed in every cell its closed extent meets.
class TileGrid {
 public:
  TileGrid(const LayoutSelection& selection, const std::vector<connect::NetTile>& tiles) {
    // The net search can list a tile once per visit: each is indexed once,
    // the first in search order (a repeat has the same fit and comes later).
    std::set<std::tuple<std::int64_t, std::int64_t, std::int64_t, std::int64_t, int>> seen;
    for (const connect::NetTile& t : tiles) {
      const db::Rect& r = t.tile.area;
      if (conducts(selection, t.tile.type) && !r.is_null() &&
          seen.emplace(r.x0, r.y0, r.x1, r.y1, static_cast<int>(t.tile.type)).second) {
        tiles_.push_back(&t);
      }
    }
    if (tiles_.empty()) {
      return;
    }
    bounds();
    choose_cell_size();
    fill();
  }

  /// The best conductor of `span` among the tiles meeting its bounding box
  /// widened across the span by a margin of 0, 1, 2, 4, ... units, at most
  /// the span's length along it (an rnode point may sit on a device
  /// terminal beside the wire): the search stops at the first margin whose
  /// best tile overlaps the whole span; ties: search order. nullptr when
  /// none overlaps it along the span or the budget is spent.
  [[nodiscard]] const connect::NetTile* conductor(const Span& span, std::size_t& budget) const {
    const Extent sx{std::min<std::int64_t>(span.a.x, span.b.x), std::max<std::int64_t>(span.a.x, span.b.x)};
    const Extent sy{std::min<std::int64_t>(span.a.y, span.b.y), std::max<std::int64_t>(span.a.y, span.b.y)};
    const std::int64_t length = span.east_west ? sx.hi - sx.lo : sy.hi - sy.lo;
    Best best;
    for (std::int64_t margin = 0;; margin = std::min(length, std::max<std::int64_t>(1, 2 * margin))) {
      const Box box = span.east_west ? Box{sx, widened(sy, margin)} : Box{widened(sx, margin), sy};
      if (!search(box, span, best, budget)) {
        return nullptr;
      }
      if ((best.tile != nullptr && best.fit.along == length) || margin >= length) {
        return best.tile;
      }
    }
  }

 private:
  struct Box {
    Extent x;
    Extent y;
  };

  struct Best {
    const connect::NetTile* tile = nullptr;
    std::uint32_t index = 0;
    Fit fit;
  };

  static Extent widened(const Extent& e, std::int64_t margin) { return {e.lo - margin, e.hi + margin}; }

  /// Weighs the tiles listed in the cells `box` meets; false when the
  /// budget is spent.
  bool search(const Box& box, const Span& span, Best& best, std::size_t& budget) const {
    if (tiles_.empty() || box.x.hi < x_.lo || box.x.lo > x_.hi || box.y.hi < y_.lo || box.y.lo > y_.hi) {
      return true;
    }
    const Extent cols{std::max<std::int64_t>(cell(box.x.lo, x_.lo), 0), std::min(cell(box.x.hi, x_.lo), cols_ - 1)};
    const Extent rows{std::max<std::int64_t>(cell(box.y.lo, y_.lo), 0), std::min(cell(box.y.hi, y_.lo), rows_ - 1)};
    for (std::int64_t row = rows.lo; row <= rows.hi; ++row) {
      for (std::int64_t col = cols.lo; col <= cols.hi; ++col) {
        if (!visit(static_cast<std::size_t>(row * cols_ + col), span, box, best, budget)) {
          return false;
        }
      }
    }
    return true;
  }

  /// True when the closed extent of `r` meets `box`.
  static bool meets(const db::Rect& r, const Box& box) {
    return r.x0 <= box.x.hi && r.x1 >= box.x.lo && r.y0 <= box.y.hi && r.y1 >= box.y.lo;
  }

  void bounds() {
    x_ = {tiles_.front()->tile.area.x0, tiles_.front()->tile.area.x1};
    y_ = {tiles_.front()->tile.area.y0, tiles_.front()->tile.area.y1};
    for (const connect::NetTile* t : tiles_) {
      const db::Rect& r = t->tile.area;
      x_ = {std::min<std::int64_t>(x_.lo, r.x0), std::max<std::int64_t>(x_.hi, r.x1)};
      y_ = {std::min<std::int64_t>(y_.lo, r.y0), std::max<std::int64_t>(y_.hi, r.y1)};
    }
  }

  /// About one cell per tile, at most 4 cells and 8 listings per tile on
  /// average (long thin tiles meet many cells): the size doubles until so.
  void choose_cell_size() {
    const auto n = static_cast<double>(tiles_.size());
    const double area = static_cast<double>(x_.hi - x_.lo + 1) * static_cast<double>(y_.hi - y_.lo + 1);
    size_ = std::max<std::int64_t>(1, static_cast<std::int64_t>(std::ceil(std::sqrt(area / n))));
    const std::size_t limit = 4 * tiles_.size() + 64;
    while (cells() > limit || listings() > 2 * limit) {
      size_ *= 2;
    }
    cols_ = cell(x_.hi, x_.lo) + 1;
    rows_ = cell(y_.hi, y_.lo) + 1;
  }

  [[nodiscard]] std::int64_t cell(std::int64_t v, std::int64_t origin) const { return (v - origin) / size_; }

  [[nodiscard]] std::size_t cells() const {
    return static_cast<std::size_t>((cell(x_.hi, x_.lo) + 1) * (cell(y_.hi, y_.lo) + 1));
  }

  [[nodiscard]] std::size_t listings() const {
    std::size_t total = 0;
    for (const connect::NetTile* t : tiles_) {
      const db::Rect& r = t->tile.area;
      total += static_cast<std::size_t>((cell(r.x1, x_.lo) - cell(r.x0, x_.lo) + 1) *
                                        (cell(r.y1, y_.lo) - cell(r.y0, y_.lo) + 1));
    }
    return total;
  }

  template <typename F>
  void each_cell(const db::Rect& r, const F& f) const {
    for (std::int64_t row = cell(r.y0, y_.lo); row <= cell(r.y1, y_.lo); ++row) {
      for (std::int64_t col = cell(r.x0, x_.lo); col <= cell(r.x1, x_.lo); ++col) {
        f(static_cast<std::size_t>(row * cols_ + col));
      }
    }
  }

  void fill() {
    start_.assign(static_cast<std::size_t>(cols_ * rows_) + 1, 0);
    for (const connect::NetTile* t : tiles_) {
      each_cell(t->tile.area, [this](std::size_t c) { ++start_[c + 1]; });
    }
    for (std::size_t c = 1; c < start_.size(); ++c) {
      start_[c] += start_[c - 1];
    }
    items_.resize(start_.back());
    std::vector<std::size_t> next(start_.begin(), start_.end() - 1);
    for (std::size_t i = 0; i < tiles_.size(); ++i) {
      each_cell(tiles_[i]->tile.area, [&](std::size_t c) { items_[next[c]++] = static_cast<std::uint32_t>(i); });
    }
  }

  /// Weighs the tiles listed in one cell; false when the budget is spent.
  /// The cell and each listing cost one step.
  bool visit(std::size_t c, const Span& span, const Box& box, Best& best, std::size_t& budget) const {
    const std::size_t steps = 1 + start_[c + 1] - start_[c];
    if (budget < steps) {
      budget = 0;
      return false;
    }
    budget -= steps;
    for (std::size_t k = start_[c]; k < start_[c + 1]; ++k) {
      const std::uint32_t i = items_[k];
      if (!meets(tiles_[i]->tile.area, box)) {
        continue;
      }
      const Fit fit = fit_of(span, tiles_[i]->tile.area);
      if (fit.along > 0 && (best.tile == nullptr || better(fit, i, best))) {
        best = Best{tiles_[i], i, fit};
      }
    }
    return true;
  }

  /// A tile listed in several cells is met again: equal fits keep the
  /// first in search order, as one scan of the tiles would.
  static bool better(const Fit& fit, std::uint32_t i, const Best& best) {
    return fit.better_than(best.fit) || (!best.fit.better_than(fit) && i < best.index);
  }

  std::vector<const connect::NetTile*> tiles_;  // the conducting tiles, in search order
  Extent x_;
  Extent y_;
  std::int64_t size_ = 1;
  std::int64_t cols_ = 0;
  std::int64_t rows_ = 0;
  std::vector<std::size_t> start_;    // cell -> its first listing
  std::vector<std::uint32_t> items_;  // listings: indices into tiles_
};

std::optional<db::Point> in_root(const db::CellDef& root, const LayoutPoint& p) {
  auto placed = place(root, p.use_path);
  if (!placed.ok()) {
    return std::nullopt;
  }
  return db::apply(placed.value().to_root, p.point);
}

SegmentSize size_of(const LayoutSelection& selection, const TileGrid& grid, const SegmentEnds& ends,
                    double microns_per_unit, std::size_t& budget) {
  const std::optional<db::Point> a = in_root(*selection.root, ends.a);
  const std::optional<db::Point> b = in_root(*selection.root, ends.b);
  if (!a || !b) {
    return {};
  }
  const std::int64_t dx = std::llabs(std::int64_t{a->x} - std::int64_t{b->x});
  const std::int64_t dy = std::llabs(std::int64_t{a->y} - std::int64_t{b->y});
  const connect::NetTile* t = grid.conductor(Span{*a, *b, dx >= dy}, budget);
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
                                                     double microns_per_unit, std::size_t search_limit) {
  auto net = find_selected_net(selection);
  if (!net.ok()) {
    return net.error();
  }
  const TileGrid grid(selection, net.value().tiles);
  std::size_t budget = search_limit;
  std::vector<SegmentSize> out;
  out.reserve(segments.size());
  for (const SegmentEnds& ends : segments) {
    out.push_back(size_of(selection, grid, ends, microns_per_unit, budget));
  }
  return out;
}

}  // namespace hefesto::sim
