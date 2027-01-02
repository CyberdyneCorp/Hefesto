// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The 2D heat map's scene (vis/heat_map.hpp).
//
// Owner: VIS.

#include "hefesto/reliability/vis/heat_map.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>
#include <utility>

namespace hefesto::reliability {

namespace overlay = view3d::overlay;
using overlay::Rgb;

namespace {

constexpr int kLegendTicks = 5;
/// The lowest intensity of an em.ratio band.
constexpr double kBandFloor = 0.5;

/// The colour of a value: the ratio bands, or the sequential map over the
/// range, linear or logarithmic.
class Painter {
 public:
  Painter(const VisDataset& d, const HeatMapOptions& o)
      : ratio_(d.quantity == FieldQuantity::em_ratio), warn_(d.warn_ratio), map_(overlay::heat_map()) {
    max_ = std::max(d.max, 0.0);
    if (ratio_) {
      max_ = std::max(max_, 1.0);  // both thresholds stay on the legend
      return;
    }
    apply_user_range(o);
    log_ = o.log_scale && max_ > 0.0;
    if (log_ && min_ <= 0.0) {
      min_ = lowest_positive(d);
    }
  }

  [[nodiscard]] double min() const { return min_; }
  [[nodiscard]] double max() const { return max_; }
  [[nodiscard]] bool log() const { return log_; }
  [[nodiscard]] const overlay::ColorMap& map() const { return map_; }

  [[nodiscard]] Rgb color(double value) const {
    if (ratio_ || !std::isfinite(value)) {
      return overlay::ratio_color(value, warn_);
    }
    if (!log_) {
      return overlay::color_of(map_, value, min_, max_);
    }
    return overlay::color_of(map_, std::log10(std::max(value, min_)), std::log10(min_), std::log10(max_));
  }

  /// em.ratio: from kBandFloor at a band's lower end to 1 at its upper end
  /// (the band above 1.0 ends at a ratio of 2); 1 for the other datasets.
  [[nodiscard]] double intensity(double value) const {
    if (!ratio_ || !std::isfinite(value)) {
      return 1.0;
    }
    const double lo = value > 1.0 ? 1.0 : value > warn_ ? warn_ : 0.0;
    const double hi = value > 1.0 ? 2.0 : value > warn_ ? 1.0 : warn_;
    const double at = hi > lo ? std::clamp((value - lo) / (hi - lo), 0.0, 1.0) : 1.0;
    return kBandFloor + (1.0 - kBandFloor) * at;
  }

 private:
  void apply_user_range(const HeatMapOptions& o) {
    const double lo = o.range_min.value_or(min_);
    const double hi = o.range_max.value_or(max_);
    if (std::isfinite(lo) && std::isfinite(hi) && lo < hi) {
      min_ = lo;
      max_ = hi;
    }
  }

  /// The lower end of a logarithmic range: the lowest positive value, at
  /// most six decades below the maximum.
  [[nodiscard]] double lowest_positive(const VisDataset& d) const {
    double low = max_;
    for (const Region& r : d.regions) {
      low = r.value > 0.0 ? std::min(low, r.value) : low;
    }
    low = std::max(low, max_ * 1e-6);
    return low < max_ ? low : max_ / 10.0;
  }

  bool ratio_ = false;
  double warn_ = 0.8;
  overlay::ColorMap map_;
  double min_ = 0.0;
  double max_ = 0.0;
  bool log_ = false;
};

/// The order regions are drawn in: those without a value first, then by
/// value, so the worst item is on top.
std::vector<std::size_t> drawing_order(const VisDataset& d) {
  std::vector<std::size_t> order(d.regions.size());
  std::iota(order.begin(), order.end(), std::size_t{0});
  const auto rank = [&](std::size_t k) {
    const double v = d.regions[k].value;
    return std::isnan(v) ? -HUGE_VAL : v;
  };
  std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return rank(a) < rank(b); });
  return order;
}

HeatRect project(const RectUm& r, const HeatView& v) {
  HeatRect out;
  out.x0 = (r.x1 - v.x0_um) * v.px_per_um;
  out.y0 = (r.y1 - v.y0_um) * v.px_per_um;
  out.x1 = (r.x2 - v.x0_um) * v.px_per_um;
  out.y1 = (r.y2 - v.y0_um) * v.px_per_um;
  return out;
}

bool visible(const HeatRect& r, const HeatView& v) {
  return r.x1 >= 0.0 && r.y1 >= 0.0 && r.x0 < v.width && r.y0 < v.height;
}

/// Grows a side thinner than a pixel to one pixel and clips to the view.
void fit_to_pixels(HeatRect& r, const HeatView& v) {
  const auto widen = [](double& lo, double& hi) {
    if (hi - lo < 1.0) {
      lo = std::floor((lo + hi) / 2.0);
      hi = lo + 1.0;
    }
  };
  widen(r.x0, r.x1);
  widen(r.y0, r.y1);
  r.x0 = std::max(r.x0, 0.0);
  r.y0 = std::max(r.y0, 0.0);
  r.x1 = std::min(r.x1, static_cast<double>(v.width));
  r.y1 = std::min(r.y1, static_cast<double>(v.height));
}

int bin_of(double lo, double hi, int size) {
  const double px = std::clamp((lo + hi) / 2.0, 0.0, static_cast<double>(size - 1));
  return static_cast<int>(px) / kMarkerBin;
}

void add_legend(HeatLegend& legend, const VisDataset& d, const Painter& painter, const HeatMapOptions& o) {
  overlay::Dataset ds;
  ds.name = std::string{overlay::quantity_name(d.quantity)};
  ds.unit = d.unit;
  ds.min = painter.min();
  ds.max = painter.max();
  legend.scale = overlay::make_legend(ds, painter.map(), kLegendTicks);
  legend.scale.notice.clear();
  if (d.quantity == FieldQuantity::em_ratio) {
    overlay::set_band_stops(legend.scale, d.warn_ratio);
    legend.thresholds = {{d.warn_ratio, "r_warn"}, {1.0, "limit"}};
  } else if (d.quantity == FieldQuantity::ir_drop && o.budget_mv) {
    legend.thresholds = {{*o.budget_mv, "budget"}};
  }
  if (painter.log()) {  // the ticks are evenly spaced on the logarithmic scale
    const double ratio = painter.max() / painter.min();
    const double last = static_cast<double>(legend.scale.ticks.size()) - 1.0;
    for (std::size_t k = 0; k < legend.scale.ticks.size() && last > 0.0; ++k) {
      const double value = painter.min() * std::pow(ratio, static_cast<double>(k) / last);
      legend.scale.ticks[k] = {value, overlay::format_with_unit(value, d.unit)};
    }
  }
  legend.log_scale = painter.log();
  legend.run_id = d.run_id;
  legend.qualifier = d.qualifier;
  legend.notice = d.unavailable.empty() ? "" : d.unavailable + ".";
  legend.notice += d.stale ? (legend.notice.empty() ? "" : " ") + std::string{"The run is stale."} : "";
  legend.notice += d.truncated ? (legend.notice.empty() ? "" : " ") + std::string{"Only the first rows are shown."} : "";
}

}  // namespace

HeatView heat_view(const view::ViewMapping& m, double um_per_unit) {
  HeatView v;
  const double px_per_unit = static_cast<double>(m.scale) / 65536.0;
  v.width = m.screen.x1 - m.screen.x0 + 1;
  v.height = m.screen.y1 - m.screen.y0 + 1;
  if (!(px_per_unit > 0.0) || !(um_per_unit > 0.0)) {
    return v;
  }
  // The layout point of the drawing area's lower-left pixel (ViewMapping:
  // pixel = ((x - surface.x0) * scale + origin) / 65536).
  const auto left = [&](std::int64_t origin, std::int32_t screen0, db::Coord surface0) {
    return surface0 + (static_cast<double>(screen0) - static_cast<double>(origin) / 65536.0) / px_per_unit;
  };
  v.px_per_um = px_per_unit / um_per_unit;
  v.x0_um = left(m.origin_x, m.screen.x0, m.surface.x0) * um_per_unit;
  v.y0_um = left(m.origin_y, m.screen.y0, m.surface.y0) * um_per_unit;
  return v;
}

HeatMapScene heat_map_scene(const VisDataset& dataset, const HeatView& view, const HeatMapOptions& options) {
  HeatMapScene scene;
  const Painter painter(dataset, options);
  const double opacity = std::clamp(options.opacity_percent, 0, 100) / 100.0;
  add_legend(scene.legend, dataset, painter, options);
  if (view.width <= 0 || view.height <= 0) {
    return scene;
  }
  std::map<std::pair<int, int>, HeatMarker> bins;
  for (const std::size_t k : drawing_order(dataset)) {
    const Region& region = dataset.regions[k];
    HeatRect r = project(region.rect, view);
    if (!visible(r, view)) {
      continue;
    }
    r.rgb = painter.color(region.value);
    r.alpha = opacity * painter.intensity(region.value);
    r.hatched = std::isnan(region.value);
    r.region = k;
    if (r.x1 - r.x0 < 1.0 && r.y1 - r.y0 < 1.0) {
      const int bx = bin_of(r.x0, r.x1, view.width);
      const int by = bin_of(r.y0, r.y1, view.height);
      bins.insert_or_assign({by, bx}, HeatMarker{bx, by, r.rgb, opacity, k});  // the highest value comes last
      continue;
    }
    fit_to_pixels(r, view);
    scene.rects.push_back(r);
  }
  for (const auto& [bin, marker] : bins) {
    scene.markers.push_back(marker);
  }
  return scene;
}

std::optional<double> drop_budget_mv(const StoredRun& run) {
  std::optional<double> out;
  const auto supplies = run.run.find("supplies");
  if (run.kind != RunKind::irdrop || supplies == run.run.end() || !supplies->is_array()) {
    return out;
  }
  for (const nlohmann::json& s : *supplies) {
    const auto budget = s.is_object() ? s.find("budgetV") : s.end();
    if (budget != s.end() && budget->is_number()) {
      const double mv = budget->get<double>() * 1e3;
      out = out ? std::min(*out, mv) : mv;
    }
  }
  return out;
}

}  // namespace hefesto::reliability
