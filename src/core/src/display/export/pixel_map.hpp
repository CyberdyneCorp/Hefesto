// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// What the SVG writer and the PNG scan-converter share (design D10): the
// view mapping from root coordinates to integer pixels, style colours in
// 8 bits, and the pixel runs of lines (outlines, label and port lines,
// cell boxes, `cross` diagonals) with their 8-bit line pattern. Pixel
// coordinates have y growing upwards from the bottom row (Magic's screen
// convention); a filled rectangle covers the half-open pixel range
// [x0, x1) x [y0, y1), as Magic's OpenGL glRecti fill does. Integer
// arithmetic only.
//
// Owner: EXPORT.

#pragma once

#include <cstdint>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/display/export/export.hpp"
#include "hefesto/display/scene.hpp"

namespace hefesto::display::export_detail {

/// A pixel rectangle, half-open, y up.
struct PixelRect {
  std::int64_t x0 = 0;
  std::int64_t y0 = 0;
  std::int64_t x1 = 0;
  std::int64_t y1 = 0;

  [[nodiscard]] bool empty() const noexcept { return x0 >= x1 || y0 >= y1; }
  friend bool operator==(const PixelRect&, const PixelRect&) = default;
};

/// A pixel position, y up.
struct Pixel {
  std::int64_t x = 0;
  std::int64_t y = 0;
};

/// The window's view mapping in integer pixels (ViewMapping semantics:
/// 1/65536 pixel per layout unit).
class PixelMap {
 public:
  PixelMap(const LayoutScene& scene, const ExportOptions& options);

  [[nodiscard]] std::int64_t width() const noexcept { return width_; }
  [[nodiscard]] std::int64_t height() const noexcept { return height_; }
  [[nodiscard]] std::int64_t scale() const noexcept { return scale_; }
  /// Pixel column of layout x (saturated far outside the window).
  [[nodiscard]] std::int64_t x(db::Coord x) const noexcept;
  /// Pixel row of layout y, counted from the bottom row.
  [[nodiscard]] std::int64_t y(db::Coord y) const noexcept;
  /// Pixel column / row of a layout coordinate in 1/8 units (font-label
  /// text boxes), integer arithmetic as x() and y().
  [[nodiscard]] std::int64_t x8(std::int64_t x) const noexcept;
  [[nodiscard]] std::int64_t y8(std::int64_t y) const noexcept;
  /// A layout x in 1/16 pixel (glyph outlines; plain double arithmetic).
  [[nodiscard]] std::int64_t x16(double x) const noexcept;
  [[nodiscard]] std::int64_t y16(double y) const noexcept;
  [[nodiscard]] PixelRect rect(const db::Rect& r) const noexcept;
  [[nodiscard]] Pixel point(db::Point p) const noexcept { return Pixel{x(p.x), y(p.y)}; }
  /// `r` clipped to the window.
  [[nodiscard]] PixelRect clip(const PixelRect& r) const noexcept;

 private:
  std::int64_t width_ = 0;
  std::int64_t height_ = 0;
  std::int64_t scale_ = 65536;
  std::int64_t origin_x_ = 0;  // 1/65536 pixel, relative to the window's left column
  std::int64_t origin_y_ = 0;  // 1/65536 pixel, relative to the window's bottom row
  db::Coord surface_x0_ = 0;
  db::Coord surface_y0_ = 0;
};

/// An 8-bit colour with its coverage (255 = opaque).
struct Rgba8 {
  std::uint8_t r = 0;
  std::uint8_t g = 0;
  std::uint8_t b = 0;
  std::uint8_t a = 255;
  friend bool operator==(const Rgba8&, const Rgba8&) = default;
};

/// A fill's colour: translucent styles get Magic's OpenGL compensation
/// (opengl_supercolor, Q-UI-35), clamped as GL clamps it, alpha = mask/127.
[[nodiscard]] Rgba8 fill_color(const ResolvedStyle& style) noexcept;
/// A line's colour: the style's colour, opaque (the renderer's lines).
[[nodiscard]] Rgba8 line_color(const ResolvedStyle& style) noexcept;
/// 0xRRGGBB to an opaque colour.
[[nodiscard]] Rgba8 rgb_color(std::uint32_t rgb) noexcept;
/// The export's background: the option, or the scene's background style.
[[nodiscard]] Rgba8 background_color(const LayoutScene& scene, const ExportOptions& options) noexcept;

/// True when the style's fill draws its rectangles and triangles.
[[nodiscard]] bool fills(const ResolvedStyle& style) noexcept;
/// The stipple of a stippled fill, nullptr for a solid one.
[[nodiscard]] const Stipple* stipple_of(const ResolvedStyle& style) noexcept;
/// Stipple test at a pixel: row 0 of the pattern is the window's bottom row,
/// the most significant bit the leftmost column (Magic's OpenGL orientation).
[[nodiscard]] bool stipple_bit(const Stipple& stipple, std::int64_t x, std::int64_t y) noexcept;

/// The visible pixels of a line from `a` to `b` in pattern `pattern` (bit i,
/// least significant first, draws pixel i mod 8 from the start; 0 and 0xFF
/// draw every pixel) as 1-pixel-wide runs clipped to the window: one run per
/// dash of an axis-parallel line, one pixel per step of any other line.
/// Both ends are included.
void line_runs(const PixelMap& map, Pixel a, Pixel b, std::int32_t pattern, std::vector<PixelRect>& out);

/// The pixel width under which a `cross` style's diagonals are skipped
/// (Magic's GR_THRESH, as the renderer skips them).
inline constexpr std::int64_t kCrossThreshold = 4;

/// The pixel runs of a label's rectangle and port lines (both writers draw
/// the same runs).
struct LabelLines {
  std::vector<PixelRect> runs;       // label rectangle sides
  std::vector<PixelRect> port_runs;  // port-connection lines
};
[[nodiscard]] LabelLines label_lines(const PixelMap& map, const SceneLabel& label);

/// The four sides of `r` as segments (bottom, right, top, left).
void box_runs(const PixelMap& map, const db::Rect& r, std::int32_t pattern, std::vector<PixelRect>& out);

/// The triangle corners of a split tile, in pixels (three corners).
[[nodiscard]] std::vector<Pixel> triangle_corners(const PixelMap& map, const SceneTriangle& t);

/// Font label glyphs are drawn only when the text is at least this many
/// pixels high (grTOGL3.c, as the renderer).
inline constexpr std::int64_t kMinGlyphPixels = 5;
/// The text height of a font label in pixels (⌊size × scale / 8 / 65536⌋).
[[nodiscard]] std::int64_t font_label_pixels(const PixelMap& map, const SceneLabel& label) noexcept;

/// Where a font label's text goes (Q-MISC-110): its unrotated text box and
/// the centre of its label rectangle in pixels (y up), and its rotation in
/// integer degrees in [0, 360). `flip` is set for a rotation in [90, 270),
/// where the glyphs are also turned by 180 degrees about the text box's
/// centre so the text reads upright (font_label_polygons).
struct FontTextPlace {
  PixelRect box;
  Pixel pivot;
  std::int32_t rotation = 0;
  bool flip = false;
};
[[nodiscard]] FontTextPlace font_text_place(const PixelMap& map, const SceneLabel& label) noexcept;

}  // namespace hefesto::display::export_detail
