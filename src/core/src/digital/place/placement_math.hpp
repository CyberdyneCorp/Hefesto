// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The arithmetic of block placement (digital-flow-mixed-signal "Placing
// block instances"; openspec/changes/m10-digital-flow design D7): exact
// decimal microns, the manufacturing-grid check with the nearest positions,
// the DEF orientations (the def-read table, shared, not copied) with the
// LibreLane MACROS aliases, the lower-left placement transform and the
// default instance names.
//
// Owner: PLACE (m10-digital-flow round 1, task 5.1).

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "hefesto/db/transform.hpp"

namespace hefesto::db {
class CellDef;
}

namespace hefesto::digital::place_detail {

/// One exact length: an integer number of 1e-9 µm (no binary rounding).
struct ExactMicrons {
  std::int64_t value = 0;

  friend constexpr auto operator<=>(const ExactMicrons&, const ExactMicrons&) = default;
};

/// Units of ExactMicrons in one micron.
inline constexpr std::int64_t kExactPerMicron = 1'000'000'000;

/// A decimal in microns (`-12.0025`, `100`, `+3.5`): at most nine fraction
/// digits and |value| below 9e9 µm; nullopt otherwise (exponents, other
/// characters, empty).
[[nodiscard]] std::optional<ExactMicrons> parse_microns(std::string_view text);

/// The decimal text of `v` with at least `min_places` fraction digits and no
/// trailing zeros beyond them ("10.000" for 10 with 3).
[[nodiscard]] std::string format_microns(ExactMicrons v, int min_places);

/// The number of fraction digits of `grid` ("0.005" -> 3).
[[nodiscard]] int fraction_places(ExactMicrons grid);

/// The nearest grid multiples at or below and at or above `v`.
struct GridNeighbours {
  ExactMicrons below;
  ExactMicrons above;
};
[[nodiscard]] GridNeighbours grid_neighbours(ExactMicrons v, ExactMicrons grid);

[[nodiscard]] constexpr bool on_grid(ExactMicrons v, ExactMicrons grid) noexcept {
  return grid.value <= 0 || v.value % grid.value == 0;
}

/// `v` in internal units of `unit` µm each; nullopt when it is not an exact
/// multiple or does not fit a coordinate.
[[nodiscard]] std::optional<db::Coord> to_internal(ExactMicrons v, ExactMicrons unit);

/// The DEF orientation index (N, S, E, W, FN, FS, FE, FW: def-read's table)
/// of `name`, also accepting the LibreLane MACROS aliases R0, MY, R90,
/// MXR90, R180, MX, R270, MYR90 when `aliases` is true.
[[nodiscard]] std::optional<std::size_t> orientation_index(std::string_view name, bool aliases);

/// The DEF orientation name of index `index` ("N" .. "FW").
[[nodiscard]] std::string_view orientation_name(std::size_t index);

/// def-read "Component placement transform": orientation `index` applied to
/// `bbox`, then translated so the transformed box's lower-left corner lands
/// on (x, y). nullopt when the result leaves the coordinate range.
[[nodiscard]] std::optional<db::Transform> lower_left_transform(const db::Rect& bbox, std::size_t index, db::Coord x,
                                                                db::Coord y);

/// `u_<block>`, or `u_<block>_<n>` with the lowest n >= 1 not used by an
/// instance of `parent`.
[[nodiscard]] std::string default_instance_name(const db::CellDef& parent, std::string_view block);

}  // namespace hefesto::digital::place_detail
