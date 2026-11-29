// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Overlay datasets and color maps (dataset.hpp; openspec/changes/
// m10-3d-view/design.md D16, task 15.1).
//
// Owner: OVERLAY (design D3).

#include <algorithm>
#include <cmath>
#include <utility>

#include "hefesto/view3d/overlay/dataset.hpp"

namespace hefesto::view3d::overlay {

std::string_view overlay_label(OverlayKind kind) noexcept {
  switch (kind) {
    case OverlayKind::none:
      return "None";
    case OverlayKind::node_capacitance:
      return "Capacitance heat map";
    case OverlayKind::coupling_capacitance:
      return "Coupling capacitance";
    case OverlayKind::resistance_network:
      return "Resistance network";
    case OverlayKind::current_density:
      return "Current density";
    case OverlayKind::ir_drop:
      return "IR drop";
    case OverlayKind::electromigration:
      return "Electromigration";
  }
  return "None";
}

bool add_value(Dataset& dataset, std::string key, double value, std::size_t cap) {
  if (dataset.values.size() >= cap) {
    dataset.truncated = true;
    return false;
  }
  dataset.values.push_back(Value{std::move(key), value});
  return true;
}

bool fit_range(Dataset& dataset) {
  bool any = false;
  double lo = 0.0;
  double hi = 0.0;
  for (const Value& v : dataset.values) {
    if (!std::isfinite(v.value)) {
      continue;
    }
    lo = any ? std::min(lo, v.value) : v.value;
    hi = any ? std::max(hi, v.value) : v.value;
    any = true;
  }
  dataset.min = lo;
  dataset.max = hi;
  return any;
}

bool passes_threshold(const Dataset& dataset, double value) noexcept {
  return std::isfinite(value) && std::abs(value) >= dataset.threshold;
}

ColorMap heat_map() {
  // matplotlib's viridis sampled at 0, 1/8, ..., 1 (reliability-visualization
  // "2D heat map": perceptually uniform, readable by color-blind viewers).
  return ColorMap{"heat",
                  {Rgb{0x44, 0x01, 0x54}, Rgb{0x47, 0x2D, 0x7B}, Rgb{0x3B, 0x52, 0x8B}, Rgb{0x2C, 0x72, 0x8E},
                   Rgb{0x21, 0x91, 0x8C}, Rgb{0x28, 0xAE, 0x80}, Rgb{0x5E, 0xC9, 0x62}, Rgb{0xAD, 0xDC, 0x30},
                   Rgb{0xFD, 0xE7, 0x25}}};
}

ColorMap diverging_map() {
  // hefesto-design-system status tokens (forge dark): info, text_primary, danger.
  return ColorMap{"diverging", {Rgb{0x5A, 0xA9, 0xF0}, Rgb{0xE8, 0xEA, 0xED}, Rgb{0xF0, 0x60, 0x5D}}};
}

namespace {

std::uint8_t mix(std::uint8_t a, std::uint8_t b, double f) noexcept {
  const double v = static_cast<double>(a) + (static_cast<double>(b) - static_cast<double>(a)) * f;
  return static_cast<std::uint8_t>(std::clamp(std::lround(v), 0L, 255L));
}

/// The position of `value` in [0, 1] over the range (0.5 for an empty one).
double position(double value, double min, double max) noexcept {
  if (min > max) {
    std::swap(min, max);
  }
  if (!(max > min)) {
    return 0.5;
  }
  // Halved so that a range wider than the largest double (max - min
  // overflowing to infinity) still gives a finite position.
  const double t = (value / 2.0 - min / 2.0) / (max / 2.0 - min / 2.0);
  return std::isfinite(t) ? std::clamp(t, 0.0, 1.0) : 0.5;
}

}  // namespace

Rgb color_of(const ColorMap& map, double value, double min, double max) {
  if (map.stops.empty() || !std::isfinite(value) || !std::isfinite(min) || !std::isfinite(max)) {
    return kNoDataColor;
  }
  if (map.stops.size() == 1) {
    return map.stops.front();
  }
  const double scaled = position(value, min, max) * static_cast<double>(map.stops.size() - 1);
  const auto lower = std::min(static_cast<std::size_t>(scaled), map.stops.size() - 2);
  const double f = scaled - static_cast<double>(lower);
  const Rgb& a = map.stops[lower];
  const Rgb& b = map.stops[lower + 1];
  return Rgb{mix(a[0], b[0], f), mix(a[1], b[1], f), mix(a[2], b[2], f)};
}

}  // namespace hefesto::view3d::overlay
