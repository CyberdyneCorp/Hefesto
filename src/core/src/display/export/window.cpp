// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The window export behind `plot svg` (capability plot-output "SVG plot";
// openspec/changes/m10-plot-route/design.md D4, D10): the scene of a layout
// window as it is drawn, written by export_svg at the pixel size of the
// window's screen area (497 x 469 for a headless window in its default
// view::kNullScreen frame).
//
// Owner: EXPORT.

#include <algorithm>
#include <cstdint>
#include <limits>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/display/export/export.hpp"

namespace hefesto::display {

namespace {

/// The window's label extent (pixels) in layout units, rounded up, in 64
/// bits and clamped so a crafted extent or scale cannot overflow.
db::Coord label_extent_units(const view::LayoutWindow& window) {
  const view::ScreenRect& e = window.label_extent();
  const std::int64_t pixels = std::max({-std::int64_t{e.x0}, -std::int64_t{e.y0}, std::int64_t{e.x1},
                                        std::int64_t{e.y1}, std::int64_t{0}});
  const std::int64_t scale = std::max<std::int64_t>(window.mapping().scale, 1);
  constexpr std::int64_t kUnit = 65536;  // ViewMapping::scale is in 1/65536 pixel per layout unit
  constexpr std::int64_t kMax = std::numeric_limits<db::Coord>::max() / 4;
  const std::int64_t capped = std::min(pixels, kMax / kUnit);
  return static_cast<db::Coord>(std::min((capped * kUnit + scale - 1) / scale, kMax));
}

}  // namespace

SceneOptions window_scene_options(const view::LayoutWindow& window, bool magic_compat) {
  SceneOptions options;
  // Clipped to the plane: with the extent below (at most a quarter of the
  // coordinate range) build_scene's growth of the area cannot overflow.
  const db::Rect& s = window.mapping().surface;
  const db::Rect plane = db::whole_plane();
  const db::Rect area{std::max(s.x0, plane.x0), std::max(s.y0, plane.y0), std::min(s.x1, plane.x1),
                      std::min(s.y1, plane.y1)};
  if (!area.is_null()) {
    options.area = area;
  }
  options.label_extent = label_extent_units(window);
  options.visible = window.visible_types();
  options.show_labels = window.labels_visible();
  options.show_cells = window.cells_visible();
  options.expanded = [&window](const db::CellUse& use) { return window.is_expanded(use); };
  options.magic_compat = magic_compat;
  return options;
}

diag::Status export_window_svg(const view::LayoutWindow& window, const WindowSources& sources, std::ostream& out) {
  const db::CellDef* root = window.root();
  if (root == nullptr || sources.tech == nullptr || sources.styles == nullptr || sources.fonts == nullptr) {
    return diag::make(codes::kExportNoCell, "The window shows no cell, or its technology or display styles are missing.");
  }
  const diag::Outcome<LayoutScene> scene = build_scene(*root, *sources.tech, *sources.styles, *sources.fonts,
                                                       window_scene_options(window, sources.magic_compat));
  if (!scene.ok()) {
    return scene.error();
  }
  return export_svg(scene.value(), window_export_options(window.mapping()), out);
}

}  // namespace hefesto::display
