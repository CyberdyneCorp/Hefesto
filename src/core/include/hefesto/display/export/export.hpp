// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// View export to SVG and PNG (capability hefesto-rendering "View export to
// SVG and PNG"; plot-output "SVG plot"; D-37, D-38, J1, Q-MISC-52;
// openspec/changes/m10-plot-route/design.md D4, D10, D18, "Area contracts"
// EXPORT). Both writers take the LayoutScene that display::build_scene
// builds for a window and draw the whole window as shown. SVG is written
// by Hefesto itself with integer pixel coordinates; PNG is drawn by an
// integer-only CPU scan-converter, so neither needs a GPU and both are
// byte-identical across platforms.
//
// Owner: EXPORT.

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <ostream>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/display/scene.hpp"
#include "hefesto/display/styles.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/view/window.hpp"

namespace hefesto::display {

namespace codes {
/// The export's pixel size is not positive, or a side exceeds 16 384
/// pixels (D18); nothing is written.
inline constexpr std::string_view kExportSize = "DISPLAY-EXPORT-001";
/// The SVG document would have more than 2 000 000 elements (D18); nothing is written.
inline constexpr std::string_view kExportElements = "DISPLAY-EXPORT-002";
/// zlib failed while compressing the PNG image; nothing is written.
inline constexpr std::string_view kExportCompress = "DISPLAY-EXPORT-003";
/// export_window_svg: the window shows no cell (or a source is missing); nothing is written.
inline constexpr std::string_view kExportNoCell = "DISPLAY-EXPORT-004";
}  // namespace codes

/// Largest PNG side in pixels (design D18).
inline constexpr int kMaxPngSide = 16384;
/// Largest SVG side in pixels: bounds the runs one line yields (Q-MISC-112).
inline constexpr int kMaxSvgSide = 16384;
/// Largest SVG document: XML elements plus path subpaths (design D18).
inline constexpr std::size_t kMaxSvgElements = 2'000'000;

/// What the export draws besides the scene.
struct ExportOptions {
  int width = 0;   // pixel size of the window's drawing area
  int height = 0;
  /// 0xRRGGBB; empty = the scene's background style (23).
  std::optional<std::uint32_t> background;
  bool transparent_background = false;  // PNG only: RGBA with a transparent background
  /// The window's view mapping (its screen area is `width` x `height`
  /// pixels); empty = the scene's bounds fitted into the pixel size as a
  /// window frames a newly loaded cell (view::load_frame, ViewMapping::fit).
  std::optional<view::ViewMapping> view;
  /// SVG element limit, clamped to kMaxSvgElements (lower values serve tests).
  std::size_t max_elements = kMaxSvgElements;
};

/// The options that export a window as shown: its view mapping and the
/// pixel size of its screen area (x1 − x0 + 1 by y1 − y0 + 1: Magic's
/// w_screenArea width, xtop − xbot, in Hefesto's inclusive pixels; 497 × 469
/// for a headless window in its default view::kNullScreen frame with its
/// border, caption and scroll bars). `plot svg` uses them.
[[nodiscard]] ExportOptions window_export_options(const view::ViewMapping& mapping) noexcept;

/// Writes the scene as an SVG 1.1 document to `out`. DISPLAY-EXPORT-001 for
/// a size that is not positive or over kMaxSvgSide and DISPLAY-EXPORT-002
/// over the element limit; nothing is written on failure.
[[nodiscard]] diag::Status export_svg(const LayoutScene& scene, const ExportOptions& options, std::ostream& out);

/// Writes the scene as a PNG image (8-bit RGB, RGBA with a transparent
/// background) to `out`. DISPLAY-EXPORT-001 for a size that is not
/// positive or over kMaxPngSide, DISPLAY-EXPORT-003 when zlib fails; nothing
/// is written on failure.
[[nodiscard]] diag::Status export_png(const LayoutScene& scene, const ExportOptions& options, std::ostream& out);

/// Added by m10-reliability R4 (reliability-visualization "Touch and
/// platform parity"): what an overlay draws on a PNG export with, above the
/// scene. Pixels, y growing upwards from the bottom row.
class ExportCanvas {
 public:
  ExportCanvas() = default;
  ExportCanvas(const ExportCanvas&) = delete;
  ExportCanvas& operator=(const ExportCanvas&) = delete;
  ExportCanvas(ExportCanvas&&) = delete;
  ExportCanvas& operator=(ExportCanvas&&) = delete;
  virtual ~ExportCanvas() = default;
  [[nodiscard]] virtual int width() const = 0;
  [[nodiscard]] virtual int height() const = 0;
  /// Blends 0xRRGGBB with opacity `alpha` (0..1) over the pixels
  /// [x0, x1) x [y0, y1), clipped to the image.
  virtual void fill(int x0, int y0, int x1, int y1, std::uint32_t rgb, double alpha) = 0;
};
using ExportOverlay = std::function<void(ExportCanvas& canvas)>;

/// export_png with `overlay` (empty: none) drawn above the scene.
[[nodiscard]] diag::Status export_png(const LayoutScene& scene, const ExportOptions& options,
                                      const ExportOverlay& overlay, std::ostream& out);

/// What export_window_svg reads besides the window (not owned).
struct WindowSources {
  const tech::Technology* tech = nullptr;
  const StyleSet* styles = nullptr;
  const FontRegistry* fonts = nullptr;
  bool magic_compat = true;
};

/// The styles of Magic's null display for `tech`'s styletype, for a session
/// that loaded no display styles: `<styletype>.7bit.dstyle` and
/// `<styletype>.7bit.std.cmap`, each the first found in ".", the styletype
/// directories and `library_dirs` (no cursor glyphs are needed to draw);
/// when either is missing or does not parse, the bundled set
/// (bundled_7bit_style_set), as `plot pnm` falls back to it. Empty only when
/// neither gives a set (no styletype, or a styletype other than `mos`).
[[nodiscard]] std::optional<StyleSet> null_display_styles(platform::FileSystem& fs, const tech::Technology& tech,
                                                          const std::vector<platform::Path>& library_dirs,
                                                          bool magic_compat);

/// The bundled `mos.7bit.dstyle` and `mos.7bit.std.cmap` (assets/display/,
/// Magic's scmos files embedded at build time; Q-MISC-44), read as Magic's
/// null display reads them and bound to `tech`'s styles section. Empty
/// unless `tech`'s styletype is `mos`. The last fallback of the `7bit`
/// styles of `plot pnm` and `plot svg`.
[[nodiscard]] std::optional<StyleSet> bundled_7bit_style_set(const tech::Technology& tech, bool magic_compat);

/// The scene options that show `window` as it is drawn: its visible layout
/// area (the view mapping's surface, grown by the window's label extent),
/// `see` state, label and subcell visibility and expansion state.
[[nodiscard]] SceneOptions window_scene_options(const view::LayoutWindow& window, bool magic_compat);

/// `plot svg` (plot-output "SVG plot"): builds the scene of `window` and
/// writes it with window_export_options. DISPLAY-EXPORT-004 for a window
/// that shows no cell or missing sources, else build_scene's or
/// export_svg's error; nothing is written on failure.
[[nodiscard]] diag::Status export_window_svg(const view::LayoutWindow& window, const WindowSources& sources,
                                             std::ostream& out);

}  // namespace hefesto::display
