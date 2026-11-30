// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: EXPORT (openspec/changes/m10-plot-route/design.md D10).

#include "display/export/pixel_map.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace hefesto::display::export_detail {

namespace {

__extension__ typedef __int128 Wide;  // NOLINT(modernize-use-using): __extension__ needs the typedef form

constexpr std::int64_t kSubpixel = 65536;
/// Pixel coordinates are saturated here: far outside any window, small
/// enough that products of two of them fit a 128-bit integer.
constexpr std::int64_t kFar = std::int64_t{1} << 40;

std::int64_t saturate(Wide v) noexcept {
  if (v > kFar) return kFar;
  if (v < -kFar) return -kFar;
  return static_cast<std::int64_t>(v);
}

/// ⌊n / d⌋ for d > 0.
Wide floor_div(Wide n, Wide d) noexcept { return n >= 0 ? n / d : -((-n + d - 1) / d); }

/// (origin + d·scale) >> 16, rounding toward minus infinity as Magic's
/// arithmetic shift does.
std::int64_t to_pixel(std::int64_t origin, std::int64_t d, std::int64_t scale) noexcept {
  const Wide v = Wide{origin} + Wide{d} * Wide{scale};
  return saturate(floor_div(v, kSubpixel));
}

std::uint8_t channel(float v) noexcept {
  const float c = std::clamp(v, 0.0F, 1.0F);
  return static_cast<std::uint8_t>(std::lround(c * 255.0F));
}

std::int64_t to_sixteenth(double v) noexcept {
  constexpr double kLimit = 1.0e15;
  return static_cast<std::int64_t>(std::llround(std::clamp(v, -kLimit, kLimit)));
}

bool solid_pattern(std::int32_t pattern) noexcept {
  const std::int32_t p = pattern & 0xFF;
  return p == 0 || p == 0xFF;
}

bool pattern_bit(std::int32_t pattern, std::int64_t i) noexcept {
  return solid_pattern(pattern) || ((pattern >> (i & 7)) & 1) != 0;
}

/// An axis-parallel line from `lo` to `hi` (inclusive) along x (row `fixed`)
/// or y (column `fixed`), cut into runs of set pattern bits, clipped.
void axis_runs(const PixelMap& map, bool horizontal, std::int64_t fixed, std::int64_t lo, std::int64_t hi,
               std::int32_t pattern, std::vector<PixelRect>& out) {
  const std::int64_t limit = horizontal ? map.width() : map.height();
  const std::int64_t across = horizontal ? map.height() : map.width();
  if (fixed < 0 || fixed >= across) return;
  const std::int64_t first = std::max<std::int64_t>(lo, 0);
  const std::int64_t last = std::min<std::int64_t>(hi, limit - 1);
  std::int64_t i = first;
  while (i <= last) {
    if (!pattern_bit(pattern, i - lo)) {
      ++i;
      continue;
    }
    std::int64_t j = i;
    while (j + 1 <= last && pattern_bit(pattern, j + 1 - lo)) ++j;
    out.push_back(horizontal ? PixelRect{i, fixed, j + 1, fixed + 1} : PixelRect{fixed, i, fixed + 1, j + 1});
    i = j + 1;
  }
}

/// a + round((t - ta)·(b - a)/(tb - ta)) for tb > ta, halves rounded up.
std::int64_t interpolate(std::int64_t t, std::int64_t ta, std::int64_t tb, std::int64_t a, std::int64_t b) noexcept {
  const Wide num = Wide{t - ta} * Wide{b - a};
  const Wide den = Wide{tb - ta};
  return saturate(Wide{a} + floor_div(2 * num + den, 2 * den));
}

/// Any other line: one pixel per step along its major axis (a DDA with
/// exact integer rounding), only over the window's columns or rows.
void sloped_runs(const PixelMap& map, Pixel a, Pixel b, std::int32_t pattern, std::vector<PixelRect>& out) {
  const bool along_x = std::llabs(b.x - a.x) >= std::llabs(b.y - a.y);
  if (!along_x) {
    std::swap(a.x, a.y);
    std::swap(b.x, b.y);
  }
  if (a.x > b.x) std::swap(a, b);
  const std::int64_t limit = along_x ? map.width() : map.height();
  const std::int64_t across = along_x ? map.height() : map.width();
  for (std::int64_t t = std::max<std::int64_t>(a.x, 0); t <= std::min<std::int64_t>(b.x, limit - 1); ++t) {
    const std::int64_t u = interpolate(t, a.x, b.x, a.y, b.y);
    if (u < 0 || u >= across || !pattern_bit(pattern, t - a.x)) continue;
    out.push_back(along_x ? PixelRect{t, u, t + 1, u + 1} : PixelRect{u, t, u + 1, t + 1});
  }
}

}  // namespace

PixelMap::PixelMap(const LayoutScene& scene, const ExportOptions& options)
    : width_(std::max(options.width, 0)), height_(std::max(options.height, 0)) {
  view::ViewMapping m;
  if (options.view) {
    m = *options.view;
  } else {
    const db::Rect frame = scene.bounds.is_null() ? db::Rect{0, 0, 1, 1} : view::load_frame(scene.bounds);
    m = view::ViewMapping::fit(view::ScreenRect{0, 0, options.width - 1, options.height - 1}, frame);
  }
  scale_ = std::max<std::int64_t>(m.scale, 1);
  origin_x_ = m.origin_x - std::int64_t{m.screen.x0} * kSubpixel;
  origin_y_ = m.origin_y - std::int64_t{m.screen.y0} * kSubpixel;
  surface_x0_ = m.surface.x0;
  surface_y0_ = m.surface.y0;
}

std::int64_t PixelMap::x(db::Coord x) const noexcept {
  return to_pixel(origin_x_, std::int64_t{x} - surface_x0_, scale_);
}

std::int64_t PixelMap::y(db::Coord y) const noexcept {
  return to_pixel(origin_y_, std::int64_t{y} - surface_y0_, scale_);
}

std::int64_t PixelMap::x8(std::int64_t x) const noexcept {
  return saturate(floor_div(8 * Wide{origin_x_} + (Wide{x} - 8 * Wide{surface_x0_}) * scale_, 8 * kSubpixel));
}

std::int64_t PixelMap::y8(std::int64_t y) const noexcept {
  return saturate(floor_div(8 * Wide{origin_y_} + (Wide{y} - 8 * Wide{surface_y0_}) * scale_, 8 * kSubpixel));
}

std::int64_t PixelMap::x16(double x) const noexcept {
  const double s = static_cast<double>(scale_);
  return to_sixteenth(((x - surface_x0_) * s + static_cast<double>(origin_x_)) / 4096.0);
}

std::int64_t PixelMap::y16(double y) const noexcept {
  const double s = static_cast<double>(scale_);
  return to_sixteenth(((y - surface_y0_) * s + static_cast<double>(origin_y_)) / 4096.0);
}

PixelRect PixelMap::rect(const db::Rect& r) const noexcept { return PixelRect{x(r.x0), y(r.y0), x(r.x1), y(r.y1)}; }

PixelRect PixelMap::clip(const PixelRect& r) const noexcept {
  return PixelRect{std::max<std::int64_t>(r.x0, 0), std::max<std::int64_t>(r.y0, 0), std::min(r.x1, width_),
                   std::min(r.y1, height_)};
}

Rgba8 fill_color(const ResolvedStyle& style) noexcept {
  const ResolvedStyle c = opengl_supercolor(style);
  return Rgba8{channel(c.r), channel(c.g), channel(c.b), channel(c.a)};
}

Rgba8 line_color(const ResolvedStyle& style) noexcept {
  return Rgba8{channel(style.r), channel(style.g), channel(style.b), 255};
}

Rgba8 rgb_color(std::uint32_t rgb) noexcept {
  return Rgba8{static_cast<std::uint8_t>((rgb >> 16) & 0xFF), static_cast<std::uint8_t>((rgb >> 8) & 0xFF),
               static_cast<std::uint8_t>(rgb & 0xFF), 255};
}

Rgba8 background_color(const LayoutScene& scene, const ExportOptions& options) noexcept {
  return options.background ? rgb_color(*options.background) : line_color(scene.background);
}

bool fills(const ResolvedStyle& style) noexcept {
  return style.fill == FillKind::solid || style.fill == FillKind::stipple;
}

const Stipple* stipple_of(const ResolvedStyle& style) noexcept {
  return style.fill == FillKind::stipple ? &style.stipple : nullptr;
}

bool stipple_bit(const Stipple& stipple, std::int64_t x, std::int64_t y) noexcept {
  const std::uint8_t row = stipple[static_cast<std::size_t>(y & 7)];
  return ((row >> (7 - (x & 7))) & 1U) != 0;
}

void line_runs(const PixelMap& map, Pixel a, Pixel b, std::int32_t pattern, std::vector<PixelRect>& out) {
  if (a.y == b.y) {
    axis_runs(map, true, a.y, std::min(a.x, b.x), std::max(a.x, b.x), pattern, out);
  } else if (a.x == b.x) {
    axis_runs(map, false, a.x, std::min(a.y, b.y), std::max(a.y, b.y), pattern, out);
  } else {
    sloped_runs(map, a, b, pattern, out);
  }
}

void box_runs(const PixelMap& map, const db::Rect& r, std::int32_t pattern, std::vector<PixelRect>& out) {
  const Pixel ll = map.point({r.x0, r.y0});
  const Pixel ur = map.point({r.x1, r.y1});
  line_runs(map, ll, Pixel{ur.x, ll.y}, pattern, out);
  line_runs(map, Pixel{ur.x, ll.y}, ur, pattern, out);
  line_runs(map, Pixel{ll.x, ur.y}, ur, pattern, out);
  line_runs(map, ll, Pixel{ll.x, ur.y}, pattern, out);
}

LabelLines label_lines(const PixelMap& map, const SceneLabel& label) {
  LabelLines lines;
  box_runs(map, label.rect, label.style.outline, lines.runs);
  for (const SceneSegment& s : label.port_lines) {
    line_runs(map, map.point(s.a), map.point(s.b), label.port_line_style.outline, lines.port_runs);
  }
  return lines;
}

std::vector<Pixel> triangle_corners(const PixelMap& map, const SceneTriangle& t) {
  const Pixel ll = map.point({t.bounds.x0, t.bounds.y0});
  const Pixel ur = map.point({t.bounds.x1, t.bounds.y1});
  const Pixel lr{ur.x, ll.y};
  const Pixel ul{ll.x, ur.y};
  if (t.diagonal == db::Diagonal::nw_se) {  // `\` from ul to lr
    return {t.right_side ? ur : ll, ul, lr};
  }
  return {t.right_side ? lr : ul, ll, ur};  // `/` from ll to ur
}

std::int64_t font_label_pixels(const PixelMap& map, const SceneLabel& label) noexcept {
  const Wide px = Wide{std::max(label.size, 0)} * Wide{map.scale()} / Wide{8 * kSubpixel};
  return saturate(px);
}

FontTextPlace font_text_place(const PixelMap& map, const SceneLabel& label) noexcept {
  const std::int64_t cx = (std::int64_t{label.rect.x0} + label.rect.x1) * 4;  // centre in 1/8 units
  const std::int64_t cy = (std::int64_t{label.rect.y0} + label.rect.y1) * 4;
  const db::Rect& t = label.text_box;
  FontTextPlace place;
  place.box = PixelRect{map.x8(cx + t.x0), map.y8(cy + t.y0), map.x8(cx + t.x1), map.y8(cy + t.y1)};
  place.pivot = Pixel{map.x8(cx), map.y8(cy)};
  place.rotation = ((label.rotation % 360) + 360) % 360;
  place.flip = place.rotation >= 90 && place.rotation < 270;
  return place;
}

}  // namespace hefesto::display::export_detail
