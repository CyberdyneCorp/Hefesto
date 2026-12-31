// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// PNG export of the heat map (vis/export.hpp). The core has no text
// renderer without Magic's font files, so the legend's text uses the small
// glyph table of legend_font.inc.
//
// Owner: VIS.

#include "hefesto/reliability/vis/export.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/view/window.hpp"

namespace hefesto::reliability {

namespace {

using display::ExportCanvas;
using view3d::overlay::Rgb;

struct Glyph {
  char character;
  std::array<std::uint8_t, 7> rows;
};

constexpr Glyph kGlyphs[] = {
#include "legend_font.inc"
};

constexpr int kGlyphWidth = 5;
constexpr int kGlyphHeight = 7;
constexpr int kAdvance = 6;
constexpr int kLineHeight = 11;
constexpr int kPadding = 8;
constexpr int kBarHeight = 10;
constexpr int kBarWidth = 180;
constexpr int kInset = 10;       // of the panel from the image's corner
constexpr int kHatchPeriod = 6;  // pixels between hatch lines
constexpr std::size_t kMaxLineChars = 60;
constexpr std::uint32_t kPanelRgb = 0x14181E;
constexpr std::uint32_t kTextRgb = 0xE8EBF0;

std::uint32_t packed(const Rgb& c) {
  return (std::uint32_t{c[0]} << 16U) | (std::uint32_t{c[1]} << 8U) | c[2];
}

const Glyph& glyph_of(char c) {
  const auto* it = std::find_if(std::begin(kGlyphs), std::end(kGlyphs), [&](const Glyph& g) { return g.character == c; });
  return it != std::end(kGlyphs) ? *it : glyph_of('?');
}

/// The text with the UTF-8 micro sign as the table's one byte, cut to the
/// panel's width.
std::string legend_text(std::string text) {
  for (std::size_t at = text.find("\xC2\xB5"); at != std::string::npos; at = text.find("\xC2\xB5", at + 1)) {
    text.replace(at, 2, "\xB5");
  }
  if (text.size() > kMaxLineChars) {
    text = text.substr(0, kMaxLineChars - 3) + "...";
  }
  return text;
}

/// Draws `text` with its top at row `top` (y up), left at `x`.
void draw_text(ExportCanvas& canvas, int x, int top, const std::string& text) {
  for (const char c : text) {
    const Glyph& g = glyph_of(c);
    for (int row = 0; row < kGlyphHeight; ++row) {
      for (int col = 0; col < kGlyphWidth; ++col) {
        if (((g.rows[static_cast<std::size_t>(row)] >> (kGlyphWidth - 1 - col)) & 1U) != 0U) {
          canvas.fill(x + col, top - row - 1, x + col + 1, top - row, kTextRgb, 1.0);
        }
      }
    }
    x += kAdvance;
  }
}

void draw_hatch(ExportCanvas& canvas, const HeatRect& r, int x0, int y0, int x1, int y1) {
  for (int y = y0; y < y1; ++y) {
    const int phase = (kHatchPeriod - (x0 + y) % kHatchPeriod) % kHatchPeriod;
    for (int x = x0 + phase; x < x1; x += kHatchPeriod) {
      canvas.fill(x, y, x + 1, y + 1, packed(r.rgb), r.alpha);
    }
  }
}

void draw_rect(ExportCanvas& canvas, const HeatRect& r) {
  const int x0 = static_cast<int>(std::lround(r.x0));
  const int y0 = static_cast<int>(std::lround(r.y0));
  const int x1 = std::max(x0 + 1, static_cast<int>(std::lround(r.x1)));
  const int y1 = std::max(y0 + 1, static_cast<int>(std::lround(r.y1)));
  if (r.hatched) {
    draw_hatch(canvas, r, x0, y0, x1, y1);
    return;
  }
  canvas.fill(x0, y0, x1, y1, packed(r.rgb), r.alpha);
}

/// The text lines below the colour bar.
std::vector<std::string> legend_lines(const HeatLegend& legend) {
  std::vector<std::string> out;
  if (!legend.scale.ticks.empty()) {
    out.push_back(legend.scale.ticks.front().label + " .. " + legend.scale.ticks.back().label +
                  (legend.log_scale ? " (log)" : ""));
  }
  for (const Threshold& t : legend.thresholds) {
    out.push_back(t.label + " " + view3d::overlay::format_with_unit(t.value, legend.scale.unit));
  }
  out.push_back("run " + legend.run_id);
  if (!legend.qualifier.empty()) {
    out.push_back(legend.qualifier);
  }
  if (!legend.notice.empty()) {
    out.push_back(legend.notice);
  }
  std::transform(out.begin(), out.end(), out.begin(), [](std::string& s) { return legend_text(std::move(s)); });
  return out;
}

/// The bar shows the colour map from the range's lower to its upper end;
/// a logarithmic legend is even in the logarithm, so the colours are the
/// map's own either way.
void draw_bar(ExportCanvas& canvas, const view3d::overlay::Legend& scale, int x, int bottom) {
  for (int k = 0; k < kBarWidth; ++k) {
    const double at = static_cast<double>(k) / (kBarWidth - 1);
    const Rgb rgb = view3d::overlay::legend_color(scale, scale.min + (scale.max - scale.min) * at);
    canvas.fill(x + k, bottom, x + k + 1, bottom + kBarHeight, packed(rgb), 1.0);
  }
}

void draw_legend(ExportCanvas& canvas, const HeatLegend& legend) {
  const std::vector<std::string> lines = legend_lines(legend);
  const std::string title =
      legend_text(legend.scale.title + (legend.scale.unit.empty() ? "" : " [" + legend.scale.unit + "]"));
  std::size_t longest = title.size();
  for (const std::string& line : lines) {
    longest = std::max(longest, line.size());
  }
  const int width = std::max(kBarWidth, static_cast<int>(longest) * kAdvance) + 2 * kPadding;
  const int height = static_cast<int>(lines.size() + 1) * kLineHeight + kBarHeight + 4 + 2 * kPadding;
  canvas.fill(kInset, kInset, kInset + width, kInset + height, kPanelRgb, 0.92);
  const int x = kInset + kPadding;
  int top = kInset + height - kPadding;
  draw_text(canvas, x, top, title);
  top -= kLineHeight;
  draw_bar(canvas, legend.scale, x, top - kBarHeight);
  top -= kBarHeight + 4;
  for (const std::string& line : lines) {
    draw_text(canvas, x, top, line);
    top -= kLineHeight;
  }
}

}  // namespace

void draw_heat_map(ExportCanvas& canvas, const HeatMapScene& scene) {
  for (const HeatRect& r : scene.rects) {
    draw_rect(canvas, r);
  }
  for (const HeatMarker& m : scene.markers) {
    canvas.fill(m.bin_x * kMarkerBin, m.bin_y * kMarkerBin, (m.bin_x + 1) * kMarkerBin, (m.bin_y + 1) * kMarkerBin,
                packed(m.rgb), m.alpha);
  }
  draw_legend(canvas, scene.legend);
}

diag::Status export_heat_map_png(const display::LayoutScene& layout, const VisDataset& dataset, double um_per_unit,
                                 const HeatMapOptions& heat, const display::ExportOptions& options,
                                 std::ostream& out) {
  display::ExportOptions exported = options;
  if (!exported.view && options.width > 0 && options.height > 0) {  // the frame export_png would use
    const db::Rect bounds = layout.bounds.is_null() ? db::Rect{0, 0, 1, 1} : view::load_frame(layout.bounds);
    exported.view = view::ViewMapping::fit(view::ScreenRect{0, 0, options.width - 1, options.height - 1}, bounds);
  }
  HeatView view = heat_view(exported.view.value_or(view::ViewMapping{}), um_per_unit);
  view.width = options.width;
  view.height = options.height;
  const HeatMapScene scene = heat_map_scene(dataset, view, heat);
  return display::export_png(layout, exported, [&](ExportCanvas& canvas) { draw_heat_map(canvas, scene); }, out);
}

}  // namespace hefesto::reliability
