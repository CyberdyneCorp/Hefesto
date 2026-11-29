// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The field-overlay data binding (field.hpp; openspec/changes/m10-3d-view/
// design.md D16, task 15.4).
//
// Owner: OVERLAY (round 7).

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

OverlayScene field_scene(const MeshModel& mesh, const editor::EditorState& editor, const WindowState& window,
                         const FieldSet& set, const GeometryOptions& options) {
  OverlayScene scene;
  scene.kind = overlay_of(set.quantity);
  scene.dataset = field_dataset(set);
  const Dataset& ds = scene.dataset;
  const bool ratio = set.quantity == FieldQuantity::em_ratio;
  const ColorMap map = heat_map();
  NetGeometry geometry(mesh, editor, window, options);
  for (std::size_t v = 0; v < ds.values.size() && !geometry.truncated(); ++v) {
    const FieldSample& s = set.samples[v];
    const Rgb rgb = ratio ? ratio_color(s.value, set.warn_ratio) : color_of(map, s.value, ds.min, ds.max);
    (void)geometry.add_region(s.area, s.type, rgb, v);
  }
  geometry.take_into(scene);
  if (ratio) {
    const ColorMap bands{"em.ratio", {ratio_color(0.0, 1.0), ratio_color(1.0, 0.0), ratio_color(2.0, 0.0)}};
    scene.legend = make_legend(ds, bands, detail::kDefaultTicks);
    add_notice(scene, "Thresholds: r_warn " + format_value(set.warn_ratio) + " and 1.0.");
  } else {
    scene.legend = make_legend(ds, map, detail::kDefaultTicks);
  }
  detail::finish_notices(scene, true, 0, "");
  return scene;
}

}  // namespace hefesto::view3d::overlay
