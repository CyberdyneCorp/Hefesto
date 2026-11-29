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
    const double value = count == 1 ? dataset.min
                                    : dataset.min + (dataset.max - dataset.min) * static_cast<double>(i) /
                                                        static_cast<double>(count - 1);
    legend.ticks.push_back(LegendTick{value, format_with_unit(value, dataset.unit)});
  }
  // The end ticks carry the range exactly (no rounding of the step).
  legend.ticks.back().value = dataset.max;
  legend.ticks.back().label = format_with_unit(dataset.max, dataset.unit);
  return legend;
}

}  // namespace hefesto::view3d::overlay
