// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Fill and density input limits (capability tapeout-fill-and-density "Fill
// and density input limits"; Q-TAPEOUT-46, approved 2026-12-02; design D15).
// The same in both magic-compat modes. At a limit the operation stops with
// TAPEOUT-FILLGEN-003 or TAPEOUT-DENSITY-007, naming the limit and the
// value; a value out of range inside a data file rejects that file with
// TAPEOUT-FILLGEN-002 or TAPEOUT-DENSITY-002 instead.
//
// The run-time caps (tiles, windows, shapes, no-fill entries, property
// values, the tile-stream spill threshold) are defined here so every fill
// workstream reads the same constants; the count checks below are pure.
//
// Owner: RECIPE.

#pragma once

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/fill/recipe/recipe.hpp"

namespace hefesto::tapeout::fill {

/// The project setting of the fill shape cap.
inline constexpr std::string_view kMaxShapesSetting = "tapeout.fill.max-shapes";
/// The largest value the setting accepts.
inline constexpr std::uint64_t kMaxShapesCeiling = 1'000'000'000;
/// The project setting naming the project's recipe file (Q-TAPEOUT-45).
inline constexpr std::string_view kRecipesSetting = "tapeout.fill.recipes";

inline constexpr std::uint64_t kDesktopMaxShapes = 50'000'000;
inline constexpr std::uint64_t kIpadMaxShapes = 10'000'000;

[[nodiscard]] constexpr std::uint64_t default_max_shapes(bool ipados) noexcept {
  return ipados ? kIpadMaxShapes : kDesktopMaxShapes;
}

/// The default of tapeout.fill.max-shapes on this build's platform.
#if defined(__APPLE__) && TARGET_OS_IOS
inline constexpr std::uint64_t kPlatformMaxShapes = default_max_shapes(true);
#else
inline constexpr std::uint64_t kPlatformMaxShapes = default_max_shapes(false);
#endif

struct Limits {
  std::size_t max_file_bytes = std::size_t{1} << 20U;          // a recipe or rule-set file
  std::size_t max_json_depth = 64;                              // nesting of a data file
  std::size_t max_recipes = 256;                                // per file
  std::size_t max_rules = 1024;                                 // per file, all rule sets
  std::size_t max_layers = 64;                                  // fill layers per recipe
  Nm min_size = 1'000;                                          // 1 µm: tile, window, step, lattice
  Nm max_size = 100'000'000;                                    // 100 mm
  std::uint64_t max_fill_tiles = 65'536;                        // sky130 tiles per run
  std::uint64_t max_windows_per_rule = 4'194'304;               // density tiles or windows
  std::uint64_t max_shapes = kPlatformMaxShapes;                // tapeout.fill.max-shapes
  std::size_t max_keepouts = 64;                                // keepouts per fill layer
  std::uint64_t max_lattice_sites = std::uint64_t{1} << 28U;    // native lattice sites per layer (one byte each)
  std::size_t max_nofill_entries = 65'536;                      // HEFESTO_NOFILL uses
  std::size_t max_property_bytes = std::size_t{1} << 20U;       // HEFESTO_NOFILL, HEFESTO_FILL_DIGEST
  std::uint64_t tile_spill_bytes = std::uint64_t{512} << 20U;   // tile streams in memory (Q-TAPEOUT-47)
};

/// The value of tapeout.fill.max-shapes: a whole number from 1 to
/// kMaxShapesCeiling; TAPEOUT-FILLGEN-003 otherwise.
[[nodiscard]] diag::Outcome<std::uint64_t> parse_max_shapes(std::string_view text);

/// ceil(extent / size) per axis for a positive size; 0 for an empty extent.
[[nodiscard]] std::uint64_t tile_count(Nm width, Nm height, Nm size) noexcept;

/// The windows of a `size`/`step` rule over a `width` x `height` region,
/// counting the backup row and column of a region not covered by whole
/// steps (the IHP placement): (n_x + backup_x) * (n_y + backup_y).
[[nodiscard]] std::uint64_t window_count(Nm width, Nm height, Nm size, Nm step) noexcept;

/// TAPEOUT-FILLGEN-003 when the sky130 tiles of the extent exceed the cap.
[[nodiscard]] diag::Status check_fill_tiles(Nm width, Nm height, Nm tile, const Limits& limits);

/// TAPEOUT-DENSITY-007 for `rule_id` when its windows exceed the cap.
[[nodiscard]] diag::Status check_rule_windows(std::string_view rule_id, Nm width, Nm height, Nm size, Nm step,
                                              const Limits& limits);

/// TAPEOUT-FILLGEN-003 when `shapes` exceeds the fill shape cap.
[[nodiscard]] diag::Status check_fill_shapes(std::uint64_t shapes, const Limits& limits);

/// TAPEOUT-FILLGEN-003 when a native layer's lattice sites or a recipe's
/// density windows exceed their caps.
[[nodiscard]] diag::Status check_lattice_sites(std::string_view layer, std::uint64_t sites, const Limits& limits);
[[nodiscard]] diag::Status check_fill_windows(std::uint64_t windows, const Limits& limits);

/// TAPEOUT-FILLGEN-003 when a HEFESTO_NOFILL list or a property value is too large.
[[nodiscard]] diag::Status check_nofill_entries(std::size_t entries, const Limits& limits);
[[nodiscard]] diag::Status check_property_value(std::string_view property, std::size_t bytes, const Limits& limits);

}  // namespace hefesto::tapeout::fill
