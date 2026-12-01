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
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/sink.hpp"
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

/// The text of the first `name` found in `dirs`; empty when none is readable.
std::optional<std::string> first_found(platform::FileSystem& fs, const std::vector<platform::Path>& dirs,
                                       const std::string& name) {
  for (const platform::Path& dir : dirs) {
    if (!fs.exists(dir / name)) {
      continue;
    }
    diag::Outcome<std::string> text = fs.read(dir / name);
    return text.ok() ? std::optional<std::string>{text.value()} : std::nullopt;
  }
  return std::nullopt;
}

/// `<styletype>.7bit.std.cmap` and `.7bit.dstyle` from the search path;
/// empty when either is missing or does not parse.
std::optional<StyleSet> searched_7bit_styles(platform::FileSystem& fs, const tech::Technology& tech,
                                             const std::vector<platform::Path>& library_dirs, bool magic_compat) {
  const std::string& family = tech.styles().style_family;
  std::vector<platform::Path> dirs{platform::Path{"."}};
  dirs.insert(dirs.end(), tech.styles().search_dirs.begin(), tech.styles().search_dirs.end());
  dirs.insert(dirs.end(), library_dirs.begin(), library_dirs.end());
  const std::string cmap_name = family + ".7bit.std.cmap";
  const std::string dstyle_name = family + ".7bit.dstyle";
  const std::optional<std::string> cmap = first_found(fs, dirs, cmap_name);
  const std::optional<std::string> dstyle = cmap ? first_found(fs, dirs, dstyle_name) : std::nullopt;
  if (!dstyle) {
    return std::nullopt;
  }
  diag::NullSink quiet;
  diag::Outcome<ColorMap> colors = parse_color_map(*cmap, cmap_name, magic_compat);
  if (!colors.ok()) {
    return std::nullopt;
  }
  StyleSet set;
  set.display_class = DisplayClass::bit7;
  set.colors = std::move(colors).value();
  diag::Outcome<StyleTable> table = parse_dstyle(*dstyle, dstyle_name, set.colors, magic_compat, quiet,
                                                 display_plane_mask(DisplayClass::bit7), 5);
  if (!table.ok()) {
    return std::nullopt;
  }
  set.table = std::move(table).value();
  set.types = resolve_type_styles(tech, set.table, quiet);
  return set;
}

}  // namespace

std::optional<StyleSet> null_display_styles(platform::FileSystem& fs, const tech::Technology& tech,
                                            const std::vector<platform::Path>& library_dirs, bool magic_compat) {
  if (tech.styles().style_family.empty()) {
    return std::nullopt;
  }
  if (auto searched = searched_7bit_styles(fs, tech, library_dirs, magic_compat)) {
    return searched;
  }
  return bundled_7bit_style_set(tech, magic_compat);  // as plot pnm (Q-MISC-44, Q-MISC-120)
}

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
