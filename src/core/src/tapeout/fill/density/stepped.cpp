// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The sky130 stepped density check, pure part (openspec/changes/m13-tapeout-fill
// design D9): the tile grid, the window and whole-chip weighting, the limits
// and the error lines of open_pdks check_density.py, plus the true-window
// values of Q-TAPEOUT-5. The geometry (per-tile flatten and coverage) is in
// stepped_run.cpp.
// Ported from open_pdks @ c6df28c1 sky130/custom/scripts/check_density.py
// (lines 180-275 and 394-825); open_pdks is Apache-2.0
// (THIRD_PARTY_NOTICES.md).
//
// Owner: COVERAGE.

#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/density/stepped.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>
#include <string>
#include <vector>


namespace hefesto::tapeout::fill {

namespace {

constexpr std::int64_t kInner = kSteppedWindowTiles - 1;  // 9 full tiles per window side

db::Coord clamp_coord(std::int64_t v) noexcept {
  return static_cast<db::Coord>(std::clamp<std::int64_t>(v, db::kPlaneMin, db::kPlaneMax));
}

std::int64_t tile_index(const SteppedShape& s, std::int64_t x, std::int64_t y) noexcept {
  return s.xtiles * y + x;
}

// Tcl: int(ceil((W + 0.0) / T)) and 1.0 - (n * T - W + 0.0) / T.
std::int64_t tiles_along(std::int64_t length, std::int64_t step) noexcept {
  return static_cast<std::int64_t>(std::ceil(static_cast<double>(length) / static_cast<double>(step)));
}
double fraction_along(std::int64_t tiles, std::int64_t length, std::int64_t step) noexcept {
  const double f = 1.0 - static_cast<double>(tiles * step - length) / static_cast<double>(step);
  return f == 0.0 ? 1.0 : f;  // "might never happen?"
}

// One window of the script (lines 424-447, repeated per layer): the 9 x 9 full tiles, the last
// column by fx, the last row by fy and the corner by both, over A.
double window_reference(std::span<const double> t, const SteppedShape& s, std::int64_t x, std::int64_t y) {
  const double fx = x == s.xtiles - kSteppedWindowTiles ? s.xfrac : 1.0;
  const double fy = y == s.ytiles - kSteppedWindowTiles ? s.yfrac : 1.0;
  const double atotal = 81.0 + 9.0 * fx + 9.0 * fy + fx * fy;
  double acc = 0.0;
  for (std::int64_t w = y; w < y + kInner; ++w) {
    const auto base = static_cast<std::size_t>(tile_index(s, x, w));
    acc += python_sum(t.subspan(base, kInner));
    acc += t[base + kInner] * fx;
  }
  const auto base = static_cast<std::size_t>(tile_index(s, x, y + kInner));
  acc += python_sum(t.subspan(base, kInner)) * fy;
  acc += t[base + kInner] * fx * fy;
  return acc / atotal;
}

// The whole chip (lines 678-688, repeated per layer).
double global_reference(std::span<const double> t, const SteppedShape& s) {
  const double xt = static_cast<double>(s.xtiles);
  const double yt = static_cast<double>(s.ytiles);
  const double atotal = ((xt - 1.0) * (yt - 1.0)) + ((yt - 1.0) * s.xfrac) + ((xt - 1.0) * s.yfrac) + (s.xfrac * s.yfrac);
  const auto row = static_cast<std::size_t>(s.xtiles - 1);
  double acc = 0.0;
  for (std::int64_t y = 0; y < s.ytiles - 1; ++y) {
    const auto base = static_cast<std::size_t>(tile_index(s, 0, y));
    acc += python_sum(t.subspan(base, row));
    acc += t[base + row] * s.xfrac;
  }
  const auto base = static_cast<std::size_t>(tile_index(s, 0, s.ytiles - 1));
  acc += python_sum(t.subspan(base, row)) * s.yfrac;
  acc += t[base + row] * s.xfrac * s.yfrac;
  return acc / atotal;
}

// The per-layer columns of the measured tiles.
struct LayerColumns {
  std::vector<double> reference;
  std::vector<std::int64_t> covered;
};

LayerColumns columns(std::span<const SteppedTile> tiles, std::size_t layer) {
  LayerColumns c;
  c.reference.reserve(tiles.size());
  c.covered.reserve(tiles.size());
  for (const SteppedTile& t : tiles) {
    c.reference.push_back(t.reference[layer]);
    c.covered.push_back(t.covered[layer]);
  }
  return c;
}

// Sums of covered and true area over the tiles [x0, x1) x [y0, y1).
struct AreaSum {
  std::int64_t covered = 0;
  std::int64_t area = 0;

  [[nodiscard]] double value() const noexcept {
    return area > 0 ? static_cast<double>(covered) / static_cast<double>(area) : 0.0;
  }
};

AreaSum area_sum(const LayerColumns& c, std::span<const SteppedTile> tiles, const SteppedShape& s, std::int64_t x0,
                 std::int64_t y0, std::int64_t x1, std::int64_t y1) {
  AreaSum sum;
  for (std::int64_t y = y0; y < y1; ++y) {
    for (std::int64_t x = x0; x < x1; ++x) {
      const auto i = static_cast<std::size_t>(tile_index(s, x, y));
      sum.covered += c.covered[i];
      sum.area += tiles[i].area;
    }
  }
  return sum;
}

db::Rect window_area(const SteppedShape& s, std::int64_t x, std::int64_t y) {
  const db::Rect lo = s.tile_box(x, y);
  const db::Rect hi = s.tile_box(x + kInner, y + kInner);
  return db::Rect{lo.x0, lo.y0, std::min(hi.x1, s.extent.x1), std::min(hi.y1, s.extent.y1)};
}

bool differs(double reference, double true_value) noexcept {
  return std::fabs(reference - true_value) >= kTrueWindowTolerance;
}

SteppedLayerResult layer_result(const SteppedLayer& layer, const LayerColumns& c, std::span<const SteppedTile> tiles,
                                const SteppedShape& s) {
  SteppedLayerResult out;
  out.windows.reserve(static_cast<std::size_t>(s.window_count()));
  for (std::int64_t y = 0; y + kInner < s.ytiles; ++y) {
    for (std::int64_t x = 0; x + kInner < s.xtiles; ++x) {
      SteppedWindow w;
      w.x = x;
      w.y = y;
      w.area = window_area(s, x, y);
      w.reference = window_reference(c.reference, s, x, y);
      w.true_value = area_sum(c, tiles, s, x, y, x + kSteppedWindowTiles, y + kSteppedWindowTiles).value();
      w.differs = differs(w.reference, w.true_value);
      w.check = check_bounds(layer, w.reference);
      out.pass = out.pass && passes(w.check);
      out.windows.push_back(w);
    }
  }
  out.global.reference = global_reference(c.reference, s);
  out.global.true_value = area_sum(c, tiles, s, 0, 0, s.xtiles, s.ytiles).value();
  out.global.differs = differs(out.global.reference, out.global.true_value);
  out.global.check = check_bounds(layer, out.global.reference);
  out.pass = out.pass && passes(out.global.check);
  return out;
}

}  // namespace

const std::array<SteppedLayer, kSteppedLayerCount>& stepped_layers() noexcept {
  // check_density.py lines 449-452 (FOM), 455-480 (POLY, no limit), 509-512
  // (LI), 541-641 (MET1-MET4), 670-673 (MET5).
  static const std::array<SteppedLayer, kSteppedLayerCount> kLayers{{
      {"FOM", "fom_all", 0.33, 0.57, 33, 57},
      {"POLY", "poly_all", std::nullopt, std::nullopt, 0, 0},
      {"LI", "li_all", 0.35, 0.60, 35, 60},
      {"MET1", "m1_all", 0.35, 0.60, 35, 60},
      {"MET2", "m2_all", 0.35, 0.60, 35, 60},
      {"MET3", "m3_all", 0.35, 0.60, 35, 60},
      {"MET4", "m4_all", 0.35, 0.60, 35, 60},
      {"MET5", "m5_all", 0.45, 0.76, 45, 76},
  }};
  return kLayers;
}

BoundCheck check_bounds(const SteppedLayer& layer, double value) noexcept {
  if (layer.informational()) {
    return BoundCheck::unbounded;
  }
  if (layer.min && value < *layer.min) {
    return BoundCheck::below;
  }
  if (layer.max && value > *layer.max) {
    return BoundCheck::above;
  }
  return BoundCheck::pass;
}

std::string stepped_error_line(const SteppedLayer& layer, BoundCheck check) {
  if (check == BoundCheck::below) {
    return "***Error:  " + std::string{layer.name} + " Density < " + std::to_string(layer.min_percent) + "%";
  }
  if (check == BoundCheck::above) {
    return "***Error:  " + std::string{layer.name} + " Density > " + std::to_string(layer.max_percent) + "%";
  }
  return {};
}

db::Rect SteppedShape::tile_box(std::int64_t x, std::int64_t y) const noexcept {
  const std::int64_t x0 = std::int64_t{extent.x0} + x * step_x;
  const std::int64_t y0 = std::int64_t{extent.y0} + y * step_y;
  return db::Rect{clamp_coord(x0), clamp_coord(y0), clamp_coord(x0 + step_x), clamp_coord(y0 + step_y)};
}

SteppedShape stepped_shape(const db::Rect& extent, std::int64_t step_x, std::int64_t step_y) {
  SteppedShape s;
  s.extent = extent;
  s.step_x = step_x;
  s.step_y = step_y;
  s.xtiles = tiles_along(extent.width(), step_x);
  s.ytiles = tiles_along(extent.height(), step_y);
  s.xfrac = fraction_along(s.xtiles, extent.width(), step_x);
  s.yfrac = fraction_along(s.ytiles, extent.height(), step_y);
  return s;
}

diag::Status check_stepped_shape(const SteppedShape& shape) {
  if (shape.xtiles < kSteppedWindowTiles || shape.ytiles < kSteppedWindowTiles) {
    return diag::make(codes::kLayoutTooSmall, "Layout is < 700um x 700um;  cannot run density checks.");
  }
  // Each factor first, so the product cannot overflow.
  if (shape.xtiles > kMaxDensityWindows || shape.ytiles > kMaxDensityWindows ||
      shape.tile_count() > kMaxDensityWindows) {
    return diag::make(codes::kDensityLimit, "The density check would measure " + std::to_string(shape.xtiles) +
                                                 " x " + std::to_string(shape.ytiles) +
                                                 " tiles, over the limit of " + std::to_string(kMaxDensityWindows) +
                                                 " density tiles or windows per rule.");
  }
  return diag::Done{};
}

double python_sum(std::span<const double> values) noexcept {
  // CPython >= 3.12 builtin_sum_impl: the int start 0 plus the first float
  // gives that float exactly; the rest are Neumaier-compensated, and the
  // compensation is added at the end when it is non-zero and finite.
  if (values.empty()) {
    return 0.0;
  }
  double f = values[0];
  double c = 0.0;
  for (std::size_t i = 1; i < values.size(); ++i) {
    const double x = values[i];
    const double t = f + x;
    if (std::fabs(f) >= std::fabs(x)) {
      c += (f - t) + x;
    } else {
      c += (x - t) + f;
    }
    f = t;
  }
  if (c != 0.0 && std::isfinite(c)) {
    f += c;
  }
  return f;
}

SteppedResult aggregate_stepped(const SteppedShape& shape, std::span<const SteppedTile> tiles) {
  SteppedResult out;
  out.shape = shape;
  const auto& layers = stepped_layers();
  for (std::size_t l = 0; l < kSteppedLayerCount; ++l) {
    out.layers[l] = layer_result(layers[l], columns(tiles, l), tiles, shape);
    out.pass = out.pass && out.layers[l].pass;
  }
  return out;
}

}  // namespace hefesto::tapeout::fill
