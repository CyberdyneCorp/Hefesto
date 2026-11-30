// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The integer-only CPU scan-converter of the PNG export (design D10):
// rectangles, split-tile triangles, 1-pixel lines in their line pattern,
// stipples and the nonzero fill of font-label glyph outlines, drawn in
// scene order into an RGBA8 buffer.
//
// Owner: EXPORT.

#pragma once

#include <cstdint>
#include <vector>

#include "display/export/pixel_map.hpp"

namespace hefesto::display::export_detail {

/// A glyph outline point in 1/16 pixel, y up.
struct Pixel16 {
  std::int64_t x = 0;
  std::int64_t y = 0;
};

class Raster {
 public:
  Raster(std::int64_t width, std::int64_t height, Rgba8 background);

  [[nodiscard]] std::int64_t width() const noexcept { return width_; }
  [[nodiscard]] std::int64_t height() const noexcept { return height_; }
  /// The pixel at column x, row y (y up).
  [[nodiscard]] Rgba8 at(std::int64_t x, std::int64_t y) const noexcept;
  /// Row `top_row` counted from the top of the image, RGBA8.
  [[nodiscard]] const std::uint8_t* row(std::int64_t top_row) const noexcept;

  /// Fills the pixels of `r` (clipped), only where `stipple` has a set bit.
  void fill_rect(const PixelRect& r, Rgba8 color, const Stipple* stipple);
  /// Fills the pixels whose centre lies in the triangle (edges included).
  void fill_triangle(const std::vector<Pixel>& corners, Rgba8 color, const Stipple* stipple);
  /// Fills the pixels whose centre is inside the contours (nonzero rule).
  void fill_nonzero(const std::vector<std::vector<Pixel16>>& contours, Rgba8 color);

 private:
  void plot(std::int64_t x, std::int64_t y, Rgba8 color) noexcept;
  void span(std::int64_t y, std::int64_t x0, std::int64_t x1, Rgba8 color, const Stipple* stipple) noexcept;

  std::int64_t width_ = 0;
  std::int64_t height_ = 0;
  std::vector<std::uint8_t> pixels_;  // RGBA8, top row first
};

/// Draws `scene` in scene order: per layer its fill (or a `cross` style's
/// diagonals), triangles and outline; per label its rectangle, port lines
/// and font glyphs; then the unexpanded-cell boxes.
void draw_scene(Raster& raster, const PixelMap& map, const LayoutScene& scene);

}  // namespace hefesto::display::export_detail
