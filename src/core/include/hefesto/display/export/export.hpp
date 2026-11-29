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
#include <optional>
#include <ostream>
#include <string_view>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/display/scene.hpp"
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
/// pixel size of its screen area (x1 − x0 + 1 by y1 − y0 + 1; 512 × 484 for
/// a headless window, view::kNullScreen). `plot svg` uses them.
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

}  // namespace hefesto::display
