// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Strip sweep over rectangles (openspec/changes/m10-diff-collab design D5,
// D6). Every operation walks the distinct y edges of its inputs; in each
// band it builds the x intervals covered by each operand, combines them, and
// merges a band's interval into the strip of the band below when both have
// the same x extent.
//
// Owner: DIFF.

#include "hefesto/collab/regions/region.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <numeric>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

namespace hefesto::collab::regions {

namespace {

struct Interval {
  std::int64_t l = 0;
  std::int64_t r = 0;
};

using Intervals = std::vector<Interval>;

enum class Op : std::uint8_t { only_a, unite, subtract, intersect };

// The boxes of one operand that cover the current band, kept as indices
// into the operand sorted by bottom.
class ActiveSet {
 public:
  explicit ActiveSet(std::span<const Box> boxes) : boxes_(boxes.begin(), boxes.end()) {
    std::sort(boxes_.begin(), boxes_.end(), [](const Box& x, const Box& y) { return x.b < y.b; });
  }

  // Moves to the band starting at `y`: adds the boxes starting at or below
  // it and drops those ending at or below it.
  void advance(std::int64_t y) {
    while (next_ < boxes_.size() && boxes_[next_].b <= y) {
      active_.push_back(next_++);
    }
    std::erase_if(active_, [&](std::size_t i) { return boxes_[i].t <= y; });
  }

  // The union of the active boxes' x extents, sorted, merged when they
  // overlap or touch.
  [[nodiscard]] Intervals intervals() const {
    Intervals out;
    out.reserve(active_.size());
    for (const std::size_t i : active_) {
      out.push_back({boxes_[i].l, boxes_[i].r});
    }
    std::sort(out.begin(), out.end(), [](const Interval& x, const Interval& y) { return x.l < y.l; });
    Intervals merged;
    for (const Interval& iv : out) {
      if (!merged.empty() && iv.l <= merged.back().r) {
        merged.back().r = std::max(merged.back().r, iv.r);
      } else {
        merged.push_back(iv);
      }
    }
    return merged;
  }

 private:
  std::vector<Box> boxes_;
  std::vector<std::size_t> active_;
  std::size_t next_ = 0;
};

Intervals unite_intervals(const Intervals& a, const Intervals& b) {
  Intervals all = a;
  all.insert(all.end(), b.begin(), b.end());
  std::sort(all.begin(), all.end(), [](const Interval& x, const Interval& y) { return x.l < y.l; });
  Intervals merged;
  for (const Interval& iv : all) {
    if (!merged.empty() && iv.l <= merged.back().r) {
      merged.back().r = std::max(merged.back().r, iv.r);
    } else {
      merged.push_back(iv);
    }
  }
  return merged;
}

// a \ b, both sorted and disjoint.
Intervals subtract_intervals(const Intervals& a, const Intervals& b) {
  Intervals out;
  std::size_t j = 0;
  for (const Interval& iv : a) {
    std::int64_t from = iv.l;
    while (j < b.size() && b[j].r <= from) {
      ++j;
    }
    for (std::size_t k = j; k < b.size() && b[k].l < iv.r; ++k) {
      if (b[k].l > from) {
        out.push_back({from, b[k].l});
      }
      from = std::max(from, b[k].r);
    }
    if (from < iv.r) {
      out.push_back({from, iv.r});
    }
  }
  return out;
}

Intervals intersect_intervals(const Intervals& a, const Intervals& b) {
  Intervals out;
  std::size_t i = 0;
  std::size_t j = 0;
  while (i < a.size() && j < b.size()) {
    const std::int64_t l = std::max(a[i].l, b[j].l);
    const std::int64_t r = std::min(a[i].r, b[j].r);
    if (l < r) {
      out.push_back({l, r});
    }
    if (a[i].r < b[j].r) {
      ++i;
    } else {
      ++j;
    }
  }
  return out;
}

Intervals combine(Op op, const Intervals& a, const Intervals& b) {
  switch (op) {
    case Op::only_a:
      return a;
    case Op::unite:
      return unite_intervals(a, b);
    case Op::subtract:
      return subtract_intervals(a, b);
    case Op::intersect:
      return intersect_intervals(a, b);
  }
  return a;
}

// The strips still open after the previous band, in x order, and the
// finished rectangles.
class StripBuilder {
 public:
  // Adds the intervals of band [y0, y1): an interval equal to an open strip
  // that ends at y0 extends it; every other open strip is closed.
  void add_band(std::int64_t y0, std::int64_t y1, const Intervals& band) {
    std::vector<Box> next;
    next.reserve(band.size());
    std::size_t j = 0;
    for (const Interval& iv : band) {
      while (j < open_.size() && open_[j].l < iv.l) {
        done_.push_back(open_[j++]);
      }
      if (j < open_.size() && open_[j].l == iv.l && open_[j].r == iv.r && open_[j].t == y0) {
        Box extended = open_[j++];
        extended.t = y1;
        next.push_back(extended);
      } else {
        next.push_back(Box{iv.l, y0, iv.r, y1});
      }
    }
    done_.insert(done_.end(), open_.begin() + static_cast<std::ptrdiff_t>(j), open_.end());
    open_ = std::move(next);
  }

  [[nodiscard]] std::vector<Box> finish() {
    done_.insert(done_.end(), open_.begin(), open_.end());
    open_.clear();
    std::sort(done_.begin(), done_.end(),
              [](const Box& x, const Box& y) { return std::pair{x.b, x.l} < std::pair{y.b, y.l}; });
    return std::move(done_);
  }

 private:
  std::vector<Box> open_;
  std::vector<Box> done_;
};

std::vector<std::int64_t> edges(std::span<const Box> a, std::span<const Box> b) {
  std::vector<std::int64_t> ys;
  ys.reserve(2 * (a.size() + b.size()));
  for (const auto side : {a, b}) {
    for (const Box& box : side) {
      ys.push_back(box.b);
      ys.push_back(box.t);
    }
  }
  std::sort(ys.begin(), ys.end());
  ys.erase(std::unique(ys.begin(), ys.end()), ys.end());
  return ys;
}

std::vector<Box> sweep(std::span<const Box> a, std::span<const Box> b, Op op) {
  const std::vector<std::int64_t> ys = edges(a, b);
  ActiveSet active_a{a};
  ActiveSet active_b{b};
  StripBuilder strips;
  for (std::size_t k = 0; k + 1 < ys.size(); ++k) {
    active_a.advance(ys[k]);
    active_b.advance(ys[k]);
    strips.add_band(ys[k], ys[k + 1], combine(op, active_a.intervals(), active_b.intervals()));
  }
  return strips.finish();
}

bool well_formed(const Box& box) {
  return box.l < box.r && box.b < box.t;
}

// Closed rectangles meet (touching edges and corners count).
bool meet(const Box& x, const Box& y) {
  return x.l <= y.r && y.l <= x.r && x.b <= y.t && y.b <= x.t;
}

class UnionFind {
 public:
  explicit UnionFind(std::size_t n) : parent_(n) { std::iota(parent_.begin(), parent_.end(), std::size_t{0}); }
  std::size_t find(std::size_t i) {
    while (parent_[i] != i) {
      parent_[i] = parent_[parent_[i]];
      i = parent_[i];
    }
    return i;
  }
  void join(std::size_t i, std::size_t j) {
    const std::size_t a = find(i);
    const std::size_t b = find(j);
    if (a != b) {
      parent_[std::max(a, b)] = std::min(a, b);
    }
  }

 private:
  std::vector<std::size_t> parent_;
};

// Joins every pair of meeting boxes: a sweep in x order keeps the boxes
// whose right edge is not left of the current box's left edge.
void join_meeting(std::span<const Box> boxes, UnionFind& sets) {
  std::vector<std::size_t> order(boxes.size());
  std::iota(order.begin(), order.end(), std::size_t{0});
  std::sort(order.begin(), order.end(), [&](std::size_t x, std::size_t y) { return boxes[x].l < boxes[y].l; });
  std::vector<std::size_t> active;
  for (const std::size_t i : order) {
    std::erase_if(active, [&](std::size_t j) { return boxes[j].r < boxes[i].l; });
    for (const std::size_t j : active) {
      if (meet(boxes[i], boxes[j])) {
        sets.join(i, j);
      }
    }
    active.push_back(i);
  }
}

bool canonical_less(const Box& x, const Box& y) {
  return std::tuple{x.b, x.l, x.r, x.t} < std::tuple{y.b, y.l, y.r, y.t};
}

bool reading_order(const Component& x, const Component& y) {
  if (x.box.t != y.box.t) {
    return x.box.t > y.box.t;
  }
  if (x.box.l != y.box.l) {
    return x.box.l < y.box.l;
  }
  return canonical_less(x.first, y.first);
}

}  // namespace

std::vector<Box> canonical(std::span<const Box> boxes) {
  std::vector<Box> valid;
  valid.reserve(boxes.size());
  std::copy_if(boxes.begin(), boxes.end(), std::back_inserter(valid), well_formed);
  return sweep(valid, {}, Op::only_a);
}

std::vector<Box> subtract(std::span<const Box> a, std::span<const Box> b) {
  return sweep(a, b, Op::subtract);
}

std::vector<Box> unite(std::span<const Box> a, std::span<const Box> b) {
  return sweep(a, b, Op::unite);
}

std::vector<Box> intersect(std::span<const Box> a, std::span<const Box> b) {
  return sweep(a, b, Op::intersect);
}

bool area(std::span<const Box> boxes, std::int64_t& out) {
  std::int64_t sum = 0;
  for (const Box& box : boxes) {
    std::int64_t w = 0;
    std::int64_t h = 0;
    std::int64_t a = 0;
    if (__builtin_sub_overflow(box.r, box.l, &w) || __builtin_sub_overflow(box.t, box.b, &h) ||
        __builtin_mul_overflow(w, h, &a) || __builtin_add_overflow(sum, a, &sum)) {
      return false;
    }
  }
  out = sum;
  return true;
}

std::vector<Component> components(std::span<const Box> boxes, std::size_t limit, bool& truncated) {
  UnionFind sets{boxes.size()};
  join_meeting(boxes, sets);
  std::vector<Component> out;
  std::vector<std::size_t> slot(boxes.size(), boxes.size());
  for (std::size_t i = 0; i < boxes.size(); ++i) {
    const std::size_t root = sets.find(i);
    if (slot[root] == boxes.size()) {
      slot[root] = out.size();
      out.push_back(Component{boxes[i], boxes[i], {}});
    }
    Component& c = out[slot[root]];
    c.box = Box{std::min(c.box.l, boxes[i].l), std::min(c.box.b, boxes[i].b), std::max(c.box.r, boxes[i].r),
                std::max(c.box.t, boxes[i].t)};
    if (canonical_less(boxes[i], c.first)) {
      c.first = boxes[i];
    }
    c.members.push_back(i);
  }
  std::sort(out.begin(), out.end(), reading_order);
  truncated = out.size() > limit;
  if (truncated) {
    out.resize(limit);
  }
  return out;
}

}  // namespace hefesto::collab::regions
