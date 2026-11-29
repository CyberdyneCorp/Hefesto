// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Overlay legends (legend.hpp; openspec/changes/m10-3d-view/design.md D16,
// task 15.1).
//
// Owner: OVERLAY (round 7).

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "hefesto/view3d/overlay/legend.hpp"

namespace hefesto::view3d::overlay {

std::string format_value(double value) {
  if (std::isnan(value)) {
    return "nan";
  }
  if (std::isinf(value)) {
    return value > 0 ? "inf" : "-inf";
  }
  std::array<char, 64> buf{};
  // snprintf's %g is locale-independent for the decimal point only under
  // the C locale, which the core runs in (no setlocale call).
  const int n = std::snprintf(buf.data(), buf.size(), "%#.3g", value);
  std::string out(buf.data(), n > 0 ? static_cast<std::size_t>(n) : 0);
  if (!out.empty() && out.back() == '.') {
    out.pop_back();
  }
  return out;
}

std::string format_with_unit(double value, const std::string& unit) {
  std::string out = format_value(value);
  if (!unit.empty()) {
    out += ' ';
    out += unit;
  }
  return out;
}

namespace {

std::string legend_notice(const Dataset& dataset) {
  std::string notice;
  const auto add = [&](const std::string& s) {
    notice += notice.empty() ? s : " " + s;
  };
  if (dataset.values.empty()) {
    add("No data.");
  }
  if (dataset.truncated) {
    add("Only the first " + std::to_string(dataset.values.size()) + " values are shown.");
  }
  if (!dataset.run_id.empty()) {
    add("Run " + dataset.run_id + ".");
  }
  if (!dataset.qualifier.empty()) {
    add("Values are " + dataset.qualifier + ".");
  }
  return notice;
}

}  // namespace

Legend make_legend(const Dataset& dataset, const ColorMap& map, int ticks) {
  Legend legend;
  legend.title = dataset.name;
  legend.unit = dataset.unit;
  legend.min = dataset.min;
  legend.max = dataset.max;
  legend.stops = map.stops;
  legend.notice = legend_notice(dataset);
  if (!std::isfinite(dataset.min) || !std::isfinite(dataset.max)) {
    return legend;
  }
  const int count = dataset.min == dataset.max ? 1 : std::clamp(ticks, kMinLegendTicks, kMaxLegendTicks);
  for (int i = 0; i < count; ++i) {
    // (1 - f) min + f max: finite for any finite range (min + (max - min) f
    // overflows when the range is wider than the largest double).
    const double f = count == 1 ? 0.0 : static_cast<double>(i) / static_cast<double>(count - 1);
    const double value = (1.0 - f) * dataset.min + f * dataset.max;
    legend.ticks.push_back(LegendTick{value, format_with_unit(value, dataset.unit)});
  }
  // The end ticks carry the range exactly (no rounding of the step).
  legend.ticks.back().value = dataset.max;
  legend.ticks.back().label = format_with_unit(dataset.max, dataset.unit);
  return legend;
}

namespace {

/// The place of `value` in [lo, hi] (halved: finite for any finite range).
double place(double value, double lo, double hi) noexcept {
  if (!(hi > lo)) {
    return 0.0;
  }
  const double t = (value / 2.0 - lo / 2.0) / (hi / 2.0 - lo / 2.0);
  return std::isfinite(t) ? std::clamp(t, 0.0, 1.0) : 0.0;
}

std::uint8_t mix(std::uint8_t a, std::uint8_t b, double f) noexcept {
  const double v = static_cast<double>(a) + (static_cast<double>(b) - static_cast<double>(a)) * f;
  return static_cast<std::uint8_t>(std::clamp(std::lround(v), 0L, 255L));
}

}  // namespace

Rgb legend_color(const Legend& legend, double value) {
  const std::size_t n = legend.stops.size();
  if (n == 0 || !std::isfinite(value)) {
    return kNoDataColor;
  }
  const bool placed = legend.positions.size() == n;
  const auto at = [&](std::size_t i) {
    return placed ? legend.positions[i] : (n > 1 ? static_cast<double>(i) / static_cast<double>(n - 1) : 0.0);
  };
  const double u = place(value, std::min(legend.min, legend.max), std::max(legend.min, legend.max));
  std::size_t i = 0;
  while (i < n && u > at(i)) {
    ++i;
  }
  if (i == 0 || i == n) {
    return i == 0 ? legend.stops.front() : legend.stops.back();
  }
  const double span = at(i) - at(i - 1);
  const double f = span > 0.0 ? (u - at(i - 1)) / span : 1.0;
  const Rgb& a = legend.stops[i - 1];
  const Rgb& b = legend.stops[i];
  return Rgb{mix(a[0], b[0], f), mix(a[1], b[1], f), mix(a[2], b[2], f)};
}

}  // namespace hefesto::view3d::overlay
