// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Instance comparison by id with the rename pass (Q-COLLAB-4) and the
// instance geometry used by regions and the flat scope
// (openspec/changes/m10-diff-collab design D6).
//
// Owner: DIFF.

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "diff_detail.hpp"

namespace hefesto::collab::diff_detail {

namespace {

using UseMap = std::map<std::string, const UseRec*, std::less<>>;

UseMap by_id(const std::vector<UseRec>& uses) {
  UseMap out;
  for (const UseRec& use : uses) {
    out.emplace(use.id, &use);
  }
  return out;
}

InstanceState state_of(const UseRec& use) {
  return InstanceState{use.id, use.child, use.transform, use.array, use.has_array};
}

// What the rename pass matches on: child, transform and array.
auto identity(const UseRec& use) {
  return std::tie(use.child, use.transform, use.array);
}

bool same_orientation(const UseRec& a, const UseRec& b) {
  return a.transform[0] == b.transform[0] && a.transform[1] == b.transform[1] && a.transform[3] == b.transform[3] &&
         a.transform[4] == b.transform[4];
}

InstanceDiff make(const std::string& id, InstanceChange change, const UseRec* from, const UseRec* to) {
  InstanceDiff d;
  d.id = id;
  d.change = change;
  if (from != nullptr) {
    d.from = state_of(*from);
    d.boxes.push_back(placed_box(*from));
  }
  if (to != nullptr) {
    d.to = state_of(*to);
    d.boxes.push_back(placed_box(*to));
  }
  return d;
}

// An id on both sides: a different child is removed plus added; otherwise
// one entry per kind of change.
void compare_pair(const std::string& id, const UseRec& a, const UseRec& b, std::vector<InstanceDiff>& out) {
  if (a.child != b.child) {
    out.push_back(make(id, InstanceChange::removed, &a, nullptr));
    out.push_back(make(id, InstanceChange::added, nullptr, &b));
    return;
  }
  if (!same_orientation(a, b)) {
    out.push_back(make(id, InstanceChange::transformed, &a, &b));
  } else if (a.transform != b.transform) {
    out.push_back(make(id, InstanceChange::moved, &a, &b));
  }
  if (a.array != b.array) {
    out.push_back(make(id, InstanceChange::array, &a, &b));
  }
}

// The unique partner of `use` among `candidates` by identity(), or nullptr.
const UseRec* unique_match(const UseRec& use, const std::vector<const UseRec*>& candidates) {
  const UseRec* found = nullptr;
  for (const UseRec* c : candidates) {
    if (identity(*c) == identity(use)) {
      if (found != nullptr) {
        return nullptr;
      }
      found = c;
    }
  }
  return found;
}

// The rename pass over the ids present on one side only: a pair matches
// when each is the other's unique match.
void rename_pass(const std::vector<const UseRec*>& only_a, const std::vector<const UseRec*>& only_b,
                 std::vector<InstanceDiff>& out) {
  std::vector<const UseRec*> renamed_b;
  for (const UseRec* a : only_a) {
    const UseRec* b = unique_match(*a, only_b);
    if (b != nullptr && unique_match(*b, only_a) == a) {
      out.push_back(make(a->id, InstanceChange::renamed, a, b));
      renamed_b.push_back(b);
    } else {
      out.push_back(make(a->id, InstanceChange::removed, a, nullptr));
    }
  }
  for (const UseRec* b : only_b) {
    if (std::find(renamed_b.begin(), renamed_b.end(), b) == renamed_b.end()) {
      out.push_back(make(b->id, InstanceChange::added, nullptr, b));
    }
  }
}

std::int64_t index_span(std::int64_t lo, std::int64_t hi) {
  return hi >= lo ? sat_add(hi, -lo) : sat_add(lo, -hi);
}

}  // namespace

std::int64_t sat_add(std::int64_t a, std::int64_t b) noexcept {
  std::int64_t out = 0;
  if (__builtin_add_overflow(a, b, &out)) {
    return b > 0 ? INT64_MAX : INT64_MIN;
  }
  return out;
}

std::int64_t sat_mul(std::int64_t a, std::int64_t b) noexcept {
  std::int64_t out = 0;
  if (__builtin_mul_overflow(a, b, &out)) {
    return (a < 0) != (b < 0) ? INT64_MIN : INT64_MAX;
  }
  return out;
}

std::pair<std::int64_t, std::int64_t> apply(const std::array<std::int64_t, 6>& t, std::int64_t x, std::int64_t y) {
  return {sat_add(sat_add(sat_mul(t[0], x), sat_mul(t[1], y)), t[2]),
          sat_add(sat_add(sat_mul(t[3], x), sat_mul(t[4], y)), t[5])};
}

std::pair<std::int64_t, std::int64_t> element_counts(const UseRec& use) {
  if (!use.has_array) {
    return {1, 1};
  }
  return {sat_add(index_span(use.array[0], use.array[1]), 1), sat_add(index_span(use.array[3], use.array[4]), 1)};
}

std::pair<std::int64_t, std::int64_t> element_offset(const UseRec& use, std::int64_t i, std::int64_t j) {
  if (!use.has_array) {
    return {0, 0};
  }
  const std::int64_t xstep = use.array[1] >= use.array[0] ? use.array[2] : sat_mul(use.array[2], -1);
  const std::int64_t ystep = use.array[4] >= use.array[3] ? use.array[5] : sat_mul(use.array[5], -1);
  return {sat_mul(i, xstep), sat_mul(j, ystep)};
}

Box placed_box(const UseRec& use) {
  // The array's extent in child coordinates: the first and last elements.
  const auto [nx, ny] = element_counts(use);
  const auto [dx, dy] = element_offset(use, nx - 1, ny - 1);
  const Box child{std::min(use.box.l, sat_add(use.box.l, dx)), std::min(use.box.b, sat_add(use.box.b, dy)),
                  std::max(use.box.r, sat_add(use.box.r, dx)), std::max(use.box.t, sat_add(use.box.t, dy))};
  const auto [x0, y0] = apply(use.transform, child.l, child.b);
  const auto [x1, y1] = apply(use.transform, child.r, child.t);
  return Box{std::min(x0, x1), std::min(y0, y1), std::max(x0, x1), std::max(y0, y1)};
}

std::vector<InstanceDiff> diff_instances(const std::vector<UseRec>& a, const std::vector<UseRec>& b) {
  const UseMap ma = by_id(a);
  const UseMap mb = by_id(b);
  std::vector<InstanceDiff> out;
  std::vector<const UseRec*> only_a;
  std::vector<const UseRec*> only_b;
  for (const auto& [id, use] : ma) {
    const auto it = mb.find(id);
    if (it == mb.end()) {
      only_a.push_back(use);
    } else {
      compare_pair(id, *use, *it->second, out);
    }
  }
  for (const auto& [id, use] : mb) {
    if (!ma.contains(id)) {
      only_b.push_back(use);
    }
  }
  rename_pass(only_a, only_b, out);
  std::stable_sort(out.begin(), out.end(), [](const InstanceDiff& x, const InstanceDiff& y) { return x.id < y.id; });
  return out;
}

}  // namespace hefesto::collab::diff_detail
