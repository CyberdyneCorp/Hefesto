// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The field-overlay data binding (field.hpp; openspec/changes/m10-3d-view/
// design.md D16, task 15.4).
//
// Owner: OVERLAY (round 7).

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "hefesto/view3d/overlay/field.hpp"
#include "view3d/overlay/internal.hpp"

namespace hefesto::view3d::overlay {

std::string_view quantity_name(FieldQuantity quantity) noexcept {
  switch (quantity) {
    case FieldQuantity::current_density:
      return "current.density";
    case FieldQuantity::ir_drop:
      return "ir.drop";
    case FieldQuantity::ir_current:
      return "ir.current";
    case FieldQuantity::em_ratio:
      return "em.ratio";
    case FieldQuantity::em_density:
      return "em.density";
    case FieldQuantity::em_cut:
      return "em.cut";
  }
  return "";
}

std::string_view default_unit(FieldQuantity quantity) noexcept {
  switch (quantity) {
    case FieldQuantity::ir_drop:
      return "mV";
    case FieldQuantity::ir_current:
    case FieldQuantity::em_cut:
      return "mA";
    case FieldQuantity::em_ratio:
      return "";
    case FieldQuantity::current_density:
    case FieldQuantity::em_density:
      return "mA/µm";
  }
  return "";
}

OverlayKind overlay_of(FieldQuantity quantity) noexcept {
  switch (quantity) {
    case FieldQuantity::current_density:
      return OverlayKind::current_density;
    case FieldQuantity::ir_drop:
    case FieldQuantity::ir_current:
      return OverlayKind::ir_drop;
    case FieldQuantity::em_ratio:
    case FieldQuantity::em_density:
    case FieldQuantity::em_cut:
      return OverlayKind::electromigration;
  }
  return OverlayKind::none;
}

Rgb ratio_color(double ratio, double warn_ratio) noexcept {
  if (!std::isfinite(ratio)) {
    return kNoDataColor;
  }
  if (ratio > 1.0) {
    return Rgb{0xF0, 0x60, 0x5D};  // danger
  }
  if (ratio > warn_ratio) {
    return Rgb{0xE5, 0xB1, 0x3A};  // warning
  }
  return Rgb{0x8A, 0x91, 0x9D};  // text_tertiary: neutral
}

namespace {

/// em.ratio's legend: the colors of ratio_color over the legend's range,
/// a hard step at each threshold (r_warn, 1.0) inside it, so the legend
/// shows the colors the prisms are drawn with and no ramp between bands.
void set_band_stops(Legend& legend, double warn_ratio) {
  const double lo = std::min(legend.min, legend.max);
  const double hi = std::max(legend.min, legend.max);
  if (!std::isfinite(lo) || !std::isfinite(hi)) {
    return;
  }
  legend.stops.clear();
  legend.positions.clear();
  const auto push = [&legend](double at, Rgb rgb) {
    legend.stops.push_back(rgb);
    legend.positions.push_back(at);
  };
  push(0.0, ratio_color(lo, warn_ratio));
  std::array<double, 2> edges{warn_ratio, 1.0};
  std::sort(edges.begin(), edges.end());
  for (const double edge : edges) {
    if (std::isfinite(edge) && edge >= lo && edge < hi) {
      const double at = std::clamp((edge / 2.0 - lo / 2.0) / (hi / 2.0 - lo / 2.0), 0.0, 1.0);
      push(at, ratio_color(edge, warn_ratio));  // a ratio at the threshold is in the lower band
      push(at, ratio_color(std::nextafter(edge, hi), warn_ratio));
    }
  }
  push(1.0, ratio_color(hi, warn_ratio));
}

}  // namespace

Dataset field_dataset(const FieldSet& set, std::size_t max_values) {
  Dataset ds;
  ds.name = std::string{quantity_name(set.quantity)};
  ds.unit = set.unit.empty() ? std::string{default_unit(set.quantity)} : set.unit;
  ds.key_kind = KeyKind::element;
  ds.run_id = set.run_id;
  ds.qualifier = set.qualifier;
  if (set.quantity == FieldQuantity::em_ratio) {
    ds.threshold = set.warn_ratio;
  }
  for (const FieldSample& s : set.samples) {
    if (!add_value(ds, s.key, s.value, max_values)) {
      break;
    }
  }
  fit_range(ds);
  return ds;
}

namespace {

/// The color of a sample's value: em.ratio by its bands, current density
/// by |value| (the dataset's range is that of |value|), the rest by value.
Rgb sample_color(const FieldSet& set, const Dataset& ds, const ColorMap& map, double value) {
  if (set.quantity == FieldQuantity::em_ratio) {
    return ratio_color(value, set.warn_ratio);
  }
  if (set.quantity == FieldQuantity::current_density) {
    return color_of(map, std::abs(value), ds.min, ds.max);
  }
  return color_of(map, value, ds.min, ds.max);
}

/// The notices of what the source could not give, and its time point.
/// A source cut at E3 (set.truncated) is not the E4 size limit, so the
/// caller marks the scene truncated after finish_notices.
void source_notices(OverlayScene& scene, const FieldSet& set) {
  if (set.no_value > 0) {
    add_notice(scene, std::to_string(set.no_value) + " items have no " + std::string{quantity_name(set.quantity)} +
                          " value (shown in grey).");
  }
  if (set.truncated) {
    add_notice(scene, "The run's data reached the input limit; only the first items were read.");
  }
  if (set.time) {
    const std::string at = "At t = " + format_with_unit(*set.time, "s") + ".";
    scene.legend.notice += scene.legend.notice.empty() ? at : " " + at;
  }
}

/// Q-MISC-119: draws sample `v` over the tiles of its net inside its area,
/// trying the seeds in order; false when none gives a tile there.
bool add_on_net(NetGeometry& geometry, const std::vector<NetSeed>& seeds, const FieldSample& s, Rgb rgb,
                std::size_t v) {
  return std::any_of(seeds.begin(), seeds.end(),
                     [&](const NetSeed& seed) { return geometry.add_net_within(seed, s.area, rgb, v) > 0; });
}

/// Draws sample `v` over its net's tiles in its area when the set gives
/// its net (Q-MISC-119), else, or when none lie there, over its area. True
/// when the sample had a net but was drawn over its area.
bool draw_sample(NetGeometry& geometry, const FieldSet& set, std::size_t v, Rgb rgb) {
  const FieldSample& s = set.samples[v];
  const bool on_net = v < set.net_seeds.size();
  if (on_net && add_on_net(geometry, set.net_seeds[v], s, rgb, v)) {
    return false;
  }
  (void)geometry.add_region(s.area, s.type, rgb, v);
  return on_net && !geometry.truncated();
}

}  // namespace

OverlayScene field_scene(const MeshModel& mesh, const editor::EditorState& editor, const WindowState& window,
                         const FieldSet& set, const GeometryOptions& options) {
  OverlayScene scene;
  scene.kind = overlay_of(set.quantity);
  scene.dataset = field_dataset(set);
  Dataset& ds = scene.dataset;
  if (set.quantity == FieldQuantity::current_density) {
    detail::fit_magnitude_range(ds);
  }
  const ColorMap map = heat_map();
  NetGeometry geometry(mesh, editor, window, options);
  std::size_t off_net = 0;  // samples with net seeds drawn over their whole area
  for (std::size_t v = 0; v < ds.values.size() && !geometry.truncated(); ++v) {
    if (draw_sample(geometry, set, v, sample_color(set, ds, map, set.samples[v].value))) {
      ++off_net;
    }
  }
  geometry.take_into(scene);
  if (off_net > 0) {
    add_notice(scene, std::to_string(off_net) +
                          " items have no net geometry in their area and are drawn over the whole area.");
  }
  scene.legend = make_legend(ds, map, detail::kDefaultTicks);
  if (set.quantity == FieldQuantity::em_ratio) {
    set_band_stops(scene.legend, set.warn_ratio);
    add_notice(scene, "Thresholds: r_warn " + format_value(set.warn_ratio) + " and 1.0.");
  }
  source_notices(scene, set);
  detail::finish_notices(scene, true, set.no_position, "items have no position");
  scene.truncated = scene.truncated || set.truncated;
  return scene;
}

}  // namespace hefesto::view3d::overlay
