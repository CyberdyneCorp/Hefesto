// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The count checks of "Fill and density input limits" (Q-TAPEOUT-46).
// Integer arithmetic only; counts saturate instead of overflowing.
//
// Owner: RECIPE.

#include "hefesto/tapeout/fill/recipe/limits.hpp"

#include <charconv>
#include <limits>
#include <string>

#include "hefesto/tapeout/fill/codes.hpp"

namespace hefesto::tapeout::fill {

namespace {

constexpr std::uint64_t kSaturated = std::numeric_limits<std::uint64_t>::max();

std::uint64_t ceil_div(Nm extent, Nm size) noexcept {
  if (extent <= 0 || size <= 0) {
    return 0;
  }
  return static_cast<std::uint64_t>(extent / size + (extent % size != 0 ? 1 : 0));
}

// Windows along one axis: whole steps that fit, plus a backup window ending
// at the far edge when the last one stops short of it.
std::uint64_t windows_on_axis(Nm extent, Nm size, Nm step) noexcept {
  if (extent <= 0 || size <= 0 || step <= 0) {
    return 0;
  }
  if (extent <= size) {
    return 1;
  }
  const Nm whole = (extent - size) / step + 1;
  const bool backup = size + (whole - 1) * step < extent;
  return static_cast<std::uint64_t>(whole) + (backup ? 1U : 0U);
}

std::uint64_t saturating_product(std::uint64_t a, std::uint64_t b) noexcept {
  if (a != 0 && b > kSaturated / a) {
    return kSaturated;
  }
  return a * b;
}

diag::Diagnostic limit(std::string_view code, std::string_view what, std::uint64_t value, std::uint64_t cap) {
  return diag::make(code, std::string{what} + " " + std::to_string(value) + " exceeds the limit of " +
                              std::to_string(cap));
}

}  // namespace

diag::Outcome<std::uint64_t> parse_max_shapes(std::string_view text) {
  std::uint64_t value = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (error != std::errc{} || end != text.data() + text.size() || value == 0 || value > kMaxShapesCeiling) {
    return diag::make(codes::kFillLimit, "setting " + std::string{kMaxShapesSetting} + ": '" +
                                             std::string{text.substr(0, 40)} + "' is not a whole number from 1 to " +
                                             std::to_string(kMaxShapesCeiling));
  }
  return value;
}

std::uint64_t tile_count(Nm width, Nm height, Nm size) noexcept {
  return saturating_product(ceil_div(width, size), ceil_div(height, size));
}

std::uint64_t window_count(Nm width, Nm height, Nm size, Nm step) noexcept {
  return saturating_product(windows_on_axis(width, size, step), windows_on_axis(height, size, step));
}

diag::Status check_fill_tiles(Nm width, Nm height, Nm tile, const Limits& limits) {
  const std::uint64_t tiles = tile_count(width, height, tile);
  if (tiles > limits.max_fill_tiles) {
    return limit(codes::kFillLimit, "fill tiles per run:", tiles, limits.max_fill_tiles);
  }
  return diag::Done{};
}

diag::Status check_rule_windows(std::string_view rule_id, Nm width, Nm height, Nm size, Nm step,
                                const Limits& limits) {
  const std::uint64_t windows = window_count(width, height, size, step);
  if (windows > limits.max_windows_per_rule) {
    return limit(codes::kDensityLimit, "rule " + std::string{rule_id} + ": windows per rule:", windows,
                 limits.max_windows_per_rule);
  }
  return diag::Done{};
}

diag::Status check_fill_shapes(std::uint64_t shapes, const Limits& limits) {
  if (shapes > limits.max_shapes) {
    return limit(codes::kFillLimit, "fill shapes per run (tapeout.fill.max-shapes):", shapes, limits.max_shapes);
  }
  return diag::Done{};
}

diag::Status check_lattice_sites(std::string_view layer, std::uint64_t sites, const Limits& limits) {
  if (sites > limits.max_lattice_sites) {
    return limit(codes::kFillLimit, "fill layer " + std::string{layer} + ": lattice sites:", sites,
                 limits.max_lattice_sites);
  }
  return diag::Done{};
}

diag::Status check_fill_windows(std::uint64_t windows, const Limits& limits) {
  if (windows > limits.max_windows_per_rule) {
    return limit(codes::kFillLimit, "fill windows per layer:", windows, limits.max_windows_per_rule);
  }
  return diag::Done{};
}

diag::Status check_nofill_entries(std::size_t entries, const Limits& limits) {
  if (entries > limits.max_nofill_entries) {
    return limit(codes::kFillLimit, "HEFESTO_NOFILL entries:", entries, limits.max_nofill_entries);
  }
  return diag::Done{};
}

diag::Status check_property_value(std::string_view property, std::size_t bytes, const Limits& limits) {
  if (bytes > limits.max_property_bytes) {
    return limit(codes::kFillLimit, std::string{property} + " value bytes:", bytes, limits.max_property_bytes);
  }
  return diag::Done{};
}

}  // namespace hefesto::tapeout::fill
