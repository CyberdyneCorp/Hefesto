// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Placement arithmetic (digital/place/placement_math.hpp).
//
// Owner: PLACE (m10-digital-flow round 1, task 5.1).

#include "digital/place/placement_math.hpp"

#include <array>
#include <limits>
#include <set>

#include "def/read/reader.hpp"
#include "hefesto/db/cell.hpp"

namespace hefesto::digital::place_detail {

namespace {

constexpr int kMaxPlaces = 9;
constexpr std::int64_t kMaxWhole = 9'000'000'000;  // µm

struct Digits {
  std::int64_t whole = 0;
  std::int64_t fraction = 0;  // scaled to nine places
  bool any = false;
};

// The digits after an optional sign; false on any other character.
bool read_digits(std::string_view text, Digits& out) {
  int places = -1;  // -1: before the point
  std::int64_t scale = kExactPerMicron;
  for (const char c : text) {
    if (c == '.' && places < 0) {
      places = 0;
      continue;
    }
    if (c < '0' || c > '9') {
      return false;
    }
    out.any = true;
    const int digit = c - '0';
    if (places < 0) {
      out.whole = out.whole * 10 + digit;
      if (out.whole > kMaxWhole) {
        return false;
      }
      continue;
    }
    if (++places > kMaxPlaces) {
      return false;
    }
    scale /= 10;
    out.fraction += digit * scale;
  }
  return out.any;
}

constexpr std::array<std::string_view, 8> kAliases{"R0", "R180", "R270", "R90", "MY", "MX", "MYR90", "MXR90"};

}  // namespace

std::optional<ExactMicrons> parse_microns(std::string_view text) {
  bool negative = false;
  if (!text.empty() && (text.front() == '-' || text.front() == '+')) {
    negative = text.front() == '-';
    text.remove_prefix(1);
  }
  Digits d;
  if (!read_digits(text, d)) {
    return std::nullopt;
  }
  const std::int64_t value = d.whole * kExactPerMicron + d.fraction;
  return ExactMicrons{negative ? -value : value};
}

std::string format_microns(ExactMicrons v, int min_places) {
  const bool negative = v.value < 0;
  const std::uint64_t magnitude = negative ? 0 - static_cast<std::uint64_t>(v.value) : static_cast<std::uint64_t>(v.value);
  const auto per = static_cast<std::uint64_t>(kExactPerMicron);
  std::string fraction = std::to_string(magnitude % per);
  fraction.insert(0, static_cast<std::size_t>(kMaxPlaces) - fraction.size(), '0');
  std::size_t keep = fraction.size();
  while (keep > static_cast<std::size_t>(min_places) && fraction[keep - 1] == '0') {
    --keep;
  }
  fraction.resize(keep);
  std::string out = (negative ? "-" : "") + std::to_string(magnitude / per);
  return fraction.empty() ? out : out + "." + fraction;
}

int fraction_places(ExactMicrons grid) {
  std::int64_t rest = grid.value % kExactPerMicron;
  if (rest < 0) {
    rest = -rest;
  }
  int places = kMaxPlaces;
  while (places > 0 && rest % 10 == 0) {
    rest /= 10;
    --places;
  }
  return rest == 0 ? 0 : places;
}

GridNeighbours grid_neighbours(ExactMicrons v, ExactMicrons grid) {
  if (grid.value <= 0) {
    return {v, v};
  }
  std::int64_t below = v.value / grid.value * grid.value;
  if (below > v.value) {
    below -= grid.value;  // truncation toward zero for negatives
  }
  const std::int64_t above = below == v.value ? below : below + grid.value;
  return {ExactMicrons{below}, ExactMicrons{above}};
}

std::optional<db::Coord> to_internal(ExactMicrons v, ExactMicrons unit) {
  if (unit.value <= 0 || v.value % unit.value != 0) {
    return std::nullopt;
  }
  const std::int64_t n = v.value / unit.value;
  if (n < std::numeric_limits<db::Coord>::min() || n > std::numeric_limits<db::Coord>::max()) {
    return std::nullopt;
  }
  return static_cast<db::Coord>(n);
}

std::optional<std::size_t> orientation_index(std::string_view name, bool aliases) {
  for (std::size_t i = 0; i < std::size(def::detail::kOrientations); ++i) {
    if (name == def::detail::kOrientations[i] || (aliases && name == kAliases[i])) {
      return i;
    }
  }
  return std::nullopt;
}

std::string_view orientation_name(std::size_t index) {
  return index < std::size(def::detail::kOrientations) ? def::detail::kOrientations[index] : std::string_view{};
}

std::optional<db::Transform> lower_left_transform(const db::Rect& bbox, std::size_t index, db::Coord x, db::Coord y) {
  const db::Transform base = def::detail::orientation_transform(index);
  const db::Rect moved = db::apply(base, bbox);
  const std::int64_t dx = std::int64_t{x} - moved.x0;
  const std::int64_t dy = std::int64_t{y} - moved.y0;
  constexpr std::int64_t lo = std::numeric_limits<db::Coord>::min();
  constexpr std::int64_t hi = std::numeric_limits<db::Coord>::max();
  const std::int64_t far_x = dx + moved.x1;
  const std::int64_t far_y = dy + moved.y1;
  if (dx < lo || dx > hi || dy < lo || dy > hi || far_x > hi || far_y > hi) {
    return std::nullopt;
  }
  return db::compose(db::translation(static_cast<db::Coord>(dx), static_cast<db::Coord>(dy)), base);
}

std::string default_instance_name(const db::CellDef& parent, std::string_view block) {
  std::set<std::string, std::less<>> taken;
  for (const auto& use : parent.uses()) {
    taken.insert(use->id);
  }
  const std::string base = "u_" + std::string{block};
  if (!taken.contains(base)) {
    return base;
  }
  for (std::size_t n = 1;; ++n) {
    std::string candidate = base + "_" + std::to_string(n);
    if (!taken.contains(candidate)) {
      return candidate;
    }
  }
}

}  // namespace hefesto::digital::place_detail
