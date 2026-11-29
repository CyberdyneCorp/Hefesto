// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Saturating 64-bit cost arithmetic of the maze engine (capability
// router-maze "Maze search safety and limits", Q-LEGACY-90 fix: Magic
// multiplies int costs by int distances in 32 bits and adds dlongs without
// a check; Hefesto widens every product to 64 bits and saturates sums and
// products at the int64 limits, in both magic-compat settings).
//
// Owner: MZ.

#pragma once

#include <cstdint>
#include <limits>

namespace hefesto::route::maze::detail {

using Cost = std::int64_t;

/// Magic's COST_MAX (DLONG_MAX >> 2): "unreachable".
inline constexpr Cost kCostMax = std::numeric_limits<Cost>::max() >> 2;
/// Magic's INT_MAX tile cost (subcell and fence estimate tiles).
inline constexpr int kIntMax = std::numeric_limits<int>::max();

[[nodiscard]] inline Cost sat_add(Cost a, Cost b) noexcept {
  Cost r = 0;
  if (__builtin_add_overflow(a, b, &r)) {
    return b > 0 ? std::numeric_limits<Cost>::max() : std::numeric_limits<Cost>::min();
  }
  return r;
}

[[nodiscard]] inline Cost sat_sub(Cost a, Cost b) noexcept {
  Cost r = 0;
  if (__builtin_sub_overflow(a, b, &r)) {
    return b < 0 ? std::numeric_limits<Cost>::max() : std::numeric_limits<Cost>::min();
  }
  return r;
}

[[nodiscard]] inline Cost sat_mul(Cost a, Cost b) noexcept {
  Cost r = 0;
  if (__builtin_mul_overflow(a, b, &r)) {
    return (a < 0) != (b < 0) ? std::numeric_limits<Cost>::min() : std::numeric_limits<Cost>::max();
  }
  return r;
}

[[nodiscard]] inline Cost abs_diff(std::int64_t a, std::int64_t b) noexcept {
  return a > b ? a - b : b - a;
}

}  // namespace hefesto::route::maze::detail
