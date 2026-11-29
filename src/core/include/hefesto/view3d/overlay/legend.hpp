// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The legend of an overlay (hefesto-3d-visualization "Parasitic and field
// overlays": "Each overlay SHALL show its legend, units and value range";
// openspec/changes/m10-3d-view/design.md D16, task 15.1). Plain data the
// front end draws: the title, the unit, the range, the color stops and the
// tick labels, each value with three significant digits in the dataset's
// unit.
//
// Owner: OVERLAY (round 7).

#pragma once

#include <string>
#include <vector>

#include "hefesto/view3d/overlay/dataset.hpp"

namespace hefesto::view3d::overlay {

struct LegendTick {
  double value = 0.0;
  std::string label;  // e.g. "94.0 fF"
};

struct Legend {
  std::string title;  // the dataset's name
  std::string unit;
  double min = 0.0;
  double max = 0.0;
  std::vector<Rgb> stops;  // the color map's stops, from min to max
  /// Per stop, its place in [0, 1] from min to max, non-decreasing; empty:
  /// the stops are evenly spaced. Two stops at one place make a hard step
  /// (em.ratio's threshold bands); a value at the step takes the lower
  /// stop's color.
  std::vector<double> positions;
  std::vector<LegendTick> ticks;  // from min to max
  /// "No data", the dataset's truncation, its run id and qualifier, or
  /// empty.
  std::string notice;
};

/// E5 (standing crafted-input limit rule, recommended value): a legend has
/// 2 to 11 ticks; other requests are clamped.
inline constexpr int kMinLegendTicks = 2;
inline constexpr int kMaxLegendTicks = 11;

/// `value` with three significant digits (C locale, `%#.3g` without a
/// trailing decimal point: 94 -> "94.0", 0.023 -> "0.0230", 1500 ->
/// "1.50e+03"); "nan", "inf" or "-inf" for a non-finite value.
[[nodiscard]] std::string format_value(double value);

/// format_value followed by " <unit>" when the unit is not empty.
[[nodiscard]] std::string format_with_unit(double value, const std::string& unit);

/// The legend of `dataset` (its min and max as they are; call fit_range
/// first) on `map`, with `ticks` ticks clamped to [kMinLegendTicks,
/// kMaxLegendTicks] evenly spaced from min to max; a single tick when
/// min == max, none when the range is not finite.
[[nodiscard]] Legend make_legend(const Dataset& dataset, const ColorMap& map, int ticks);

/// The color the legend shows at `value`: the stops (at `positions`, or
/// evenly spaced) interpolated at the value's place in [min, max] (0 for an
/// empty range, clamped outside it); kNoDataColor without stops or for a
/// non-finite value.
[[nodiscard]] Rgb legend_color(const Legend& legend, double value);

}  // namespace hefesto::view3d::overlay
