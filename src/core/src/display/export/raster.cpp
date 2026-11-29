// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: EXPORT (openspec/changes/m10-plot-route/design.md D10).

#include "display/export/raster.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>

namespace hefesto::display::export_detail {

namespace {

__extension__ typedef __int128 Wide;  // NOLINT(modernize-use-using): __extension__ needs the typedef form

std::uint8_t blend_channel(std::uint8_t src, std::uint8_t dst, std::uint8_t alpha) noexcept {
  const unsigned v = (unsigned{src} * alpha + unsigned{dst} * (255U - alpha) + 127U) / 255U;
  return static_cast<std::uint8_t>(v);
}

/// Twice the signed area of (a, b, p), all in doubled pixel coordinates.
Wide edge(Pixel a, Pixel b, Pixel p) noexcept {
  return Wide{b.x - a.x} * Wide{p.y - a.y} - Wide{b.y - a.y} * Wide{p.x - a.x};
}

bool inside_triangle(const std::vector<Pixel>& c2, Wide orientation, Pixel p) noexcept {
  for (std::size_t i = 0; i < 3; ++i) {
    const Wide e = edge(c2[i], c2[(i + 1) % 3], p);
    if ((orientation > 0 && e < 0) || (orientation < 0 && e > 0)) return false;
  }
  return true;
}

std::int64_t floor_div(std::int64_t n, std::int64_t d) noexcept { return n >= 0 ? n / d : -((-n + d - 1) / d); }
std::int64_t ceil_div(std::int64_t n, std::int64_t d) noexcept { return -floor_div(-n, d); }

struct Crossing {
  std::int64_t x = 0;  // 1/16 pixel
  int winding = 0;
};

/// The crossing of edge p-q with the horizontal line at `yc` (1/16 pixel);
/// an edge covers [min y, max y), a horizontal edge none.
std::optional<Crossing> crossing(Pixel16 p, Pixel16 q, std::int64_t yc) {
  if (p.y == q.y || yc < std::min(p.y, q.y) || yc >= std::max(p.y, q.y)) return std::nullopt;
  // x = p.x + floor((yc - p.y)(q.x - p.x) / (q.y - p.y)), with a positive divisor.
  const bool up = q.y > p.y;
  const Wide num = Wide{yc - p.y} * Wide{q.x - p.x} * (up ? 1 : -1);
  const Wide den = up ? Wide{q.y - p.y} : Wide{p.y - q.y};
  const Wide step = num >= 0 ? num / den : -((-num + den - 1) / den);
  return Crossing{p.x + static_cast<std::int64_t>(step), up ? 1 : -1};
}

/// The crossings of the contours with the horizontal line at `yc` (1/16
/// pixel), sorted by x.
std::vector<Crossing> crossings(const std::vector<std::vector<Pixel16>>& contours, std::int64_t yc) {
  std::vector<Crossing> out;
  for (const auto& contour : contours) {
    for (std::size_t i = 0; i < contour.size(); ++i) {
      if (const auto c = crossing(contour[i], contour[(i + 1) % contour.size()], yc)) out.push_back(*c);
    }
  }
  std::sort(out.begin(), out.end(), [](const Crossing& a, const Crossing& b) {
    return a.x != b.x ? a.x < b.x : a.winding < b.winding;
  });
  return out;
}

/// The lowest and highest y of the contours' points; false when they have none.
bool bounds16(const std::vector<std::vector<Pixel16>>& contours, std::int64_t& lo, std::int64_t& hi) {
  bool any = false;
  for (const auto& contour : contours) {
    for (const Pixel16& p : contour) {
      lo = any ? std::min(lo, p.y) : p.y;
      hi = any ? std::max(hi, p.y) : p.y;
      any = true;
    }
  }
  return any;
}

void draw_runs(Raster& raster, const std::vector<PixelRect>& runs, Rgba8 color) {
  for (const PixelRect& r : runs) raster.fill_rect(r, color, nullptr);
}

/// Draws the runs of one line at a time, so memory stays bounded by the
/// window's size whatever the number of lines.
void draw_line(Raster& raster, const PixelMap& map, Pixel a, Pixel b, std::int32_t pattern, Rgba8 color,
               std::vector<PixelRect>& scratch) {
  scratch.clear();
  line_runs(map, a, b, pattern, scratch);
  draw_runs(raster, scratch, color);
}

void draw_cross(Raster& raster, const PixelMap& map, const SceneLayer& layer) {
  const Rgba8 color = line_color(layer.style);
  std::vector<PixelRect> scratch;
  for (const db::Rect& r : layer.rects) {
    const PixelRect p = map.rect(r);
    if (p.x1 - p.x0 < kCrossThreshold || p.y1 - p.y0 < kCrossThreshold) continue;
    draw_line(raster, map, Pixel{p.x0, p.y0}, Pixel{p.x1, p.y1}, layer.style.outline, color, scratch);
    draw_line(raster, map, Pixel{p.x0, p.y1}, Pixel{p.x1, p.y0}, layer.style.outline, color, scratch);
  }
}

void draw_layer(Raster& raster, const PixelMap& map, const SceneLayer& layer) {
  if (fills(layer.style)) {
    const Rgba8 color = fill_color(layer.style);
    const Stipple* stipple = stipple_of(layer.style);
    for (const db::Rect& r : layer.rects) raster.fill_rect(map.rect(r), color, stipple);
    for (const SceneTriangle& t : layer.triangles) raster.fill_triangle(triangle_corners(map, t), color, stipple);
  } else if (layer.style.fill == FillKind::cross) {
    draw_cross(raster, map, layer);
  }
  const Rgba8 color = line_color(layer.style);
  std::vector<PixelRect> scratch;
  for (const SceneSegment& s : layer.outline) {
    draw_line(raster, map, map.point(s.a), map.point(s.b), layer.style.outline, color, scratch);
  }
}

void draw_glyphs(Raster& raster, const PixelMap& map, const SceneLabel& label) {
  if (!label.font_label || font_label_pixels(map, label) < kMinGlyphPixels) return;
  std::vector<std::vector<Pixel16>> contours;
  contours.reserve(label.outline_polygons.size());
  for (const auto& polygon : label.outline_polygons) {
    auto& contour = contours.emplace_back();
    contour.reserve(polygon.size());
    for (const PointF& p : polygon) contour.push_back(Pixel16{map.x16(p.x), map.y16(p.y)});
  }
  raster.fill_nonzero(contours, line_color(label.style));
}

void draw_label(Raster& raster, const PixelMap& map, const SceneLabel& label) {
  const LabelLines lines = label_lines(map, label);
  draw_runs(raster, lines.runs, line_color(label.style));
  draw_runs(raster, lines.port_runs, line_color(label.port_line_style));
  draw_glyphs(raster, map, label);
}

}  // namespace

Raster::Raster(std::int64_t width, std::int64_t height, Rgba8 background)
    : width_(width), height_(height), pixels_(static_cast<std::size_t>(width * height * 4)) {
  for (std::size_t i = 0; i < pixels_.size(); i += 4) {
    pixels_[i] = background.r;
    pixels_[i + 1] = background.g;
    pixels_[i + 2] = background.b;
    pixels_[i + 3] = background.a;
  }
}

Rgba8 Raster::at(std::int64_t x, std::int64_t y) const noexcept {
  const std::uint8_t* p = row(height_ - 1 - y) + x * 4;
  return Rgba8{p[0], p[1], p[2], p[3]};
}

const std::uint8_t* Raster::row(std::int64_t top_row) const noexcept {
  const std::ptrdiff_t offset = top_row * width_ * 4;  // std::int64_t is long or long long
  return pixels_.data() + offset;
}

void Raster::plot(std::int64_t x, std::int64_t y, Rgba8 color) noexcept {
  const std::ptrdiff_t offset = ((height_ - 1 - y) * width_ + x) * 4;
  std::uint8_t* p = pixels_.data() + offset;
  if (color.a == 255) {
    p[0] = color.r;
    p[1] = color.g;
    p[2] = color.b;
    p[3] = 255;
    return;
  }
  p[0] = blend_channel(color.r, p[0], color.a);
  p[1] = blend_channel(color.g, p[1], color.a);
  p[2] = blend_channel(color.b, p[2], color.a);
  p[3] = static_cast<std::uint8_t>(color.a + (unsigned{p[3]} * (255U - color.a) + 127U) / 255U);
}

void Raster::span(std::int64_t y, std::int64_t x0, std::int64_t x1, Rgba8 color, const Stipple* stipple) noexcept {
  for (std::int64_t x = std::max<std::int64_t>(x0, 0); x < std::min(x1, width_); ++x) {
    if (stipple == nullptr || stipple_bit(*stipple, x, y)) plot(x, y, color);
  }
}

void Raster::fill_rect(const PixelRect& r, Rgba8 color, const Stipple* stipple) {
  const std::int64_t y0 = std::max<std::int64_t>(r.y0, 0);
  const std::int64_t y1 = std::min(r.y1, height_);
  for (std::int64_t y = y0; y < y1; ++y) span(y, r.x0, r.x1, color, stipple);
}

void Raster::fill_triangle(const std::vector<Pixel>& corners, Rgba8 color, const Stipple* stipple) {
  std::vector<Pixel> c2;  // doubled, so that pixel centres are integers
  for (const Pixel& c : corners) c2.push_back(Pixel{2 * c.x, 2 * c.y});
  const Wide orientation = edge(c2[0], c2[1], c2[2]);
  if (orientation == 0) return;
  const auto [xmin, xmax] = std::minmax({corners[0].x, corners[1].x, corners[2].x});
  const auto [ymin, ymax] = std::minmax({corners[0].y, corners[1].y, corners[2].y});
  for (std::int64_t y = std::max<std::int64_t>(ymin, 0); y < std::min(ymax, height_); ++y) {
    for (std::int64_t x = std::max<std::int64_t>(xmin, 0); x < std::min(xmax, width_); ++x) {
      if (!inside_triangle(c2, orientation, Pixel{2 * x + 1, 2 * y + 1})) continue;
      if (stipple == nullptr || stipple_bit(*stipple, x, y)) plot(x, y, color);
    }
  }
}

void Raster::fill_nonzero(const std::vector<std::vector<Pixel16>>& contours, Rgba8 color) {
  std::int64_t lo = 0;
  std::int64_t hi = 0;
  if (!bounds16(contours, lo, hi)) return;  // no points (a label of spaces): nothing to fill
  const std::int64_t first = std::max<std::int64_t>(ceil_div(lo - 8, 16), 0);
  const std::int64_t last = std::min(ceil_div(hi - 8, 16), height_);
  for (std::int64_t y = first; y < last; ++y) {
    const std::vector<Crossing> xs = crossings(contours, 16 * y + 8);
    int winding = 0;
    for (std::size_t i = 0; i + 1 < xs.size(); ++i) {
      winding += xs[i].winding;
      if (winding == 0) continue;
      span(y, ceil_div(xs[i].x - 8, 16), ceil_div(xs[i + 1].x - 8, 16), color, nullptr);
    }
  }
}

void draw_scene(Raster& raster, const PixelMap& map, const LayoutScene& scene) {
  for (const SceneLayer& layer : scene.layers) draw_layer(raster, map, layer);
  for (const SceneLabel& label : scene.labels) draw_label(raster, map, label);
  for (const SceneCell& cell : scene.cells) {
    std::vector<PixelRect> runs;
    box_runs(map, cell.bbox, cell.style.outline, runs);
    draw_runs(raster, runs, line_color(cell.style));
  }
}

}  // namespace hefesto::display::export_detail
