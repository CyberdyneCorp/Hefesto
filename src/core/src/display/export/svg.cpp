// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The SVG export (design D10): an SVG 1.1 document with integer pixel
// coordinates, in scene order. One <pattern> (and the <mask> that applies
// it) per stipple used; one <g> per scene layer (one style) with its fill
// as a <path> of merged rectangles and triangles, a `cross` style's
// diagonals and its outline as <path>s of the same 1-pixel runs the PNG
// scan-converter draws; per label a <g> with its rectangle and port lines
// and its text as <text>; per unexpanded cell a <rect> and its two
// captions. No scripts, no external references, no embedded fonts.
//
// Owner: EXPORT.

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "display/export/pixel_map.hpp"
#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/display/export/export.hpp"

namespace hefesto::display {

namespace {

using export_detail::Pixel;
using export_detail::PixelMap;
using export_detail::PixelRect;
using export_detail::Rgba8;

constexpr std::string_view kFontFamily = "Helvetica, Arial, sans-serif";
constexpr std::int64_t kTextOffset = 5;  // Magic's TEXTOFFSET (graphics/grText.c)
/// Magic's bitmap label fonts (small .. xlarge, X pixel sizes) and their cap
/// heights (the height of `B`, 0.727 of the size, rounded).
constexpr std::array<std::int64_t, 4> kLabelSizes{10, 14, 18, 24};
constexpr std::array<std::int64_t, 4> kLabelCaps{7, 10, 13, 17};
/// dbwBBoxFunc: cell captions in the large font, skipped when the box is
/// smaller than the text "BBB" in that font.
constexpr std::int64_t kCaptionSize = 18;
constexpr std::int64_t kCaptionMinWidth = 36;
constexpr std::int64_t kCaptionMinHeight = 13;

std::string num(std::int64_t v) { return std::to_string(v); }

std::string hex(Rgba8 c) {
  constexpr std::string_view kDigits = "0123456789abcdef";
  std::string out = "#";
  for (const std::uint8_t v : {c.r, c.g, c.b}) {
    out.push_back(kDigits[v >> 4]);
    out.push_back(kDigits[v & 15]);
  }
  return out;
}

/// ` fill="#rrggbb"` plus ` fill-opacity="0.ddd"` for a translucent colour.
std::string fill_attr(Rgba8 c) {
  std::string out = " fill=\"" + hex(c) + "\"";
  if (c.a == 255) return out;
  const unsigned thousandths = (unsigned{c.a} * 1000U + 127U) / 255U;
  std::string digits = std::to_string(thousandths);
  digits.insert(0, 3 - std::min<std::size_t>(digits.size(), 3), '0');
  return out + " fill-opacity=\"0." + digits + "\"";
}

/// The first byte of a UTF-8 sequence: its length and the range allowed for
/// the second byte (RFC 3629: no overlong forms, no surrogates, nothing past
/// U+10FFFF); length 0 for a byte that cannot start one.
struct Utf8Lead {
  std::size_t length = 0;
  unsigned char lo = 0x80;
  unsigned char hi = 0xBF;
};

Utf8Lead utf8_lead(unsigned char c) noexcept {
  if (c >= 0xC2 && c <= 0xDF) return {2, 0x80, 0xBF};
  if (c == 0xE0) return {3, 0xA0, 0xBF};
  if (c == 0xED) return {3, 0x80, 0x9F};
  if (c >= 0xE1 && c <= 0xEF) return {3, 0x80, 0xBF};
  if (c == 0xF0) return {4, 0x90, 0xBF};
  if (c == 0xF4) return {4, 0x80, 0x8F};
  if (c >= 0xF1 && c <= 0xF3) return {4, 0x80, 0xBF};
  return {};
}

/// The length of the well-formed UTF-8 sequence starting at `s[i]` that
/// encodes an XML 1.0 character, 0 otherwise (U+FFFE and U+FFFF are not
/// XML characters).
std::size_t utf8_length(std::string_view s, std::size_t i) {
  const Utf8Lead lead = utf8_lead(static_cast<unsigned char>(s[i]));
  if (lead.length == 0 || i + lead.length > s.size()) return 0;
  const auto second = static_cast<unsigned char>(s[i + 1]);
  if (second < lead.lo || second > lead.hi) return 0;
  for (std::size_t k = 2; k < lead.length; ++k) {
    if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) return 0;
  }
  if (s.substr(i, lead.length) == "\xEF\xBF\xBE" || s.substr(i, lead.length) == "\xEF\xBF\xBF") return 0;
  return lead.length;
}

/// XML character data: markup characters escaped, control characters and
/// invalid UTF-8 replaced by U+FFFD so the document stays well formed.
std::string escape(std::string_view s) {
  std::string out;
  for (std::size_t i = 0; i < s.size();) {
    const auto c = static_cast<unsigned char>(s[i]);
    if (c >= 0x80) {
      const std::size_t n = utf8_length(s, i);
      out.append(n == 0 ? std::string_view{"\xEF\xBF\xBD"} : s.substr(i, n));
      i += n == 0 ? 1 : n;
      continue;
    }
    switch (c) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      default: out.append(c < 0x20 ? std::string_view{"\xEF\xBF\xBD"} : s.substr(i, 1));
    }
    ++i;
  }
  return out;
}

/// Grows `p` by `r` when `r` repeats it, or shares its x range and abuts it
/// vertically, or shares its y range and abuts it horizontally.
bool absorb(PixelRect& p, const PixelRect& r) noexcept {
  if (p == r) return true;  // the four sides of a zero-size label rectangle
  if (p.x0 == r.x0 && p.x1 == r.x1 && (p.y1 == r.y0 || r.y1 == p.y0)) {
    p.y0 = std::min(p.y0, r.y0);
    p.y1 = std::max(p.y1, r.y1);
    return true;
  }
  if (p.y0 == r.y0 && p.y1 == r.y1 && (p.x1 == r.x0 || r.x1 == p.x0)) {
    p.x0 = std::min(p.x0, r.x0);
    p.x1 = std::max(p.x1, r.x1);
    return true;
  }
  return false;
}

/// The subpaths of one <path>: rectangles clipped to the window, empty ones
/// dropped, each absorbed into the previous one where it can be. It holds at
/// most `budget` rectangles (the elements the document may still have), so
/// many long lines cannot grow it past the element limit before it is
/// counted; full() tells that the budget was passed.
class RunSet {
 public:
  RunSet(const PixelMap& map, std::size_t budget) : map_(map), budget_(budget) {}

  void add(const PixelRect& raw) {
    const PixelRect r = map_.clip(raw);
    if (full_ || r.empty() || (!rects_.empty() && absorb(rects_.back(), r))) return;
    if (rects_.size() >= budget_) {
      full_ = true;
      return;
    }
    rects_.push_back(r);
  }
  void add(const std::vector<PixelRect>& runs) {
    for (const PixelRect& r : runs) add(r);
  }
  /// The runs of a line from `a` to `b` in `pattern` (export_detail::line_runs).
  void line(Pixel a, Pixel b, std::int32_t pattern) {
    scratch_.clear();
    export_detail::line_runs(map_, a, b, pattern, scratch_);
    add(scratch_);
  }

  [[nodiscard]] bool full() const noexcept { return full_; }
  [[nodiscard]] const std::vector<PixelRect>& rects() const noexcept { return rects_; }

 private:
  const PixelMap& map_;
  std::size_t budget_;
  bool full_ = false;
  std::vector<PixelRect> rects_;
  std::vector<PixelRect> scratch_;
};

class SvgWriter {
 public:
  SvgWriter(const PixelMap& map, std::size_t limit) : map_(map), limit_(limit) {}

  [[nodiscard]] bool over() const noexcept { return count_ > limit_; }
  [[nodiscard]] std::size_t count() const noexcept { return count_; }
  [[nodiscard]] const std::string& document() const noexcept { return doc_; }

  void write(const LayoutScene& scene, Rgba8 background);

 private:
  /// Counts `n` elements; false once the limit is passed.
  bool element(std::size_t n = 1) {
    count_ += n;
    return !over();
  }
  /// The elements the document may still have.
  [[nodiscard]] std::size_t budget() const noexcept { return over() ? 0 : limit_ - count_; }
  [[nodiscard]] RunSet runs() const { return RunSet(map_, budget()); }
  [[nodiscard]] std::int64_t top(std::int64_t y) const noexcept { return map_.height() - y; }  // y up to y down

  void defs(const LayoutScene& scene);
  void pattern(const Stipple& stipple, std::size_t id);
  void layer(const SceneLayer& layer);
  void runs_path(const RunSet& runs, Rgba8 color, const std::string& extra = {});
  void lines_path(const std::vector<PixelRect>& runs, Rgba8 color);
  void triangles_path(const SceneLayer& layer, const std::string& attrs);
  void cross_path(const SceneLayer& layer);
  void label(const SceneLabel& label);
  void label_text(const SceneLabel& label);
  void bitmap_text(const SceneLabel& label);
  void font_text(const SceneLabel& label);
  void cell(const SceneCell& cell);
  void caption(const std::string& text, std::int64_t x, std::int64_t y, Rgba8 color);
  [[nodiscard]] std::string mask_of(const ResolvedStyle& style) const;

  const PixelMap& map_;
  std::size_t limit_;
  std::size_t count_ = 0;
  std::string doc_;
  std::vector<Stipple> stipples_;  // first-use order; mask i applies stipple i
};

void SvgWriter::write(const LayoutScene& scene, Rgba8 background) {
  const std::string w = num(map_.width());
  const std::string h = num(map_.height());
  doc_ += "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
  doc_ += "<svg xmlns=\"http://www.w3.org/2000/svg\" version=\"1.1\" width=\"" + w + "\" height=\"" + h +
          "\" viewBox=\"0 0 " + w + " " + h + "\" shape-rendering=\"crispEdges\">\n";
  element();
  defs(scene);
  doc_ += "<rect width=\"" + w + "\" height=\"" + h + "\"" + fill_attr(background) + "/>\n";
  element();
  for (const SceneLayer& l : scene.layers) {
    if (over()) return;
    layer(l);
  }
  for (const SceneLabel& l : scene.labels) {
    if (over()) return;
    label(l);
  }
  for (const SceneCell& c : scene.cells) {
    if (over()) return;
    cell(c);
  }
  doc_ += "</svg>\n";
}

void SvgWriter::defs(const LayoutScene& scene) {
  for (const SceneLayer& l : scene.layers) {
    const Stipple* s = export_detail::stipple_of(l.style);
    if (s == nullptr || (l.rects.empty() && l.triangles.empty())) continue;
    if (std::find(stipples_.begin(), stipples_.end(), *s) == stipples_.end()) stipples_.push_back(*s);
  }
  if (stipples_.empty()) return;
  doc_ += "<defs>\n";
  element();
  for (std::size_t i = 0; i < stipples_.size(); ++i) pattern(stipples_[i], i);
  doc_ += "</defs>\n";
}

/// The pattern's local row `ly` (0 at the top) is stipple row (H − 1 − ly)
/// mod 8, so row 0 of the stipple lands on the window's bottom row.
void SvgWriter::pattern(const Stipple& stipple, std::size_t id) {
  const std::string w = num(map_.width());
  const std::string h = num(map_.height());
  doc_ += "<pattern id=\"p" + num(static_cast<std::int64_t>(id)) +
          "\" width=\"8\" height=\"8\" patternUnits=\"userSpaceOnUse\">\n";
  element();
  for (std::int64_t ly = 0; ly < 8; ++ly) {
    const std::uint8_t bits = stipple[static_cast<std::size_t>((map_.height() - 1 - ly) & 7)];
    for (int x = 0; x < 8;) {
      if (((bits >> (7 - x)) & 1U) == 0) {
        ++x;
        continue;
      }
      int end = x;
      while (end < 8 && ((bits >> (7 - end)) & 1U) != 0) ++end;
      doc_ += "<rect x=\"" + num(x) + "\" y=\"" + num(ly) + "\" width=\"" + num(end - x) +
              "\" height=\"1\" fill=\"#ffffff\"/>\n";
      element();
      x = end;
    }
  }
  doc_ += "</pattern>\n<mask id=\"m" + num(static_cast<std::int64_t>(id)) +
          "\" maskUnits=\"userSpaceOnUse\" x=\"0\" y=\"0\" width=\"" + w + "\" height=\"" + h + "\"><rect width=\"" +
          w + "\" height=\"" + h + "\" fill=\"url(#p" + num(static_cast<std::int64_t>(id)) + ")\"/></mask>\n";
  element(2);
}

std::string SvgWriter::mask_of(const ResolvedStyle& style) const {
  const Stipple* s = export_detail::stipple_of(style);
  if (s == nullptr) return {};
  const auto at = std::find(stipples_.begin(), stipples_.end(), *s) - stipples_.begin();
  return " mask=\"url(#m" + num(at) + ")\"";
}

void SvgWriter::runs_path(const RunSet& runs, Rgba8 color, const std::string& extra) {
  const std::vector<PixelRect>& rects = runs.rects();
  if (runs.full()) {
    count_ = limit_ + 1;  // more subpaths than the document may still have
    return;
  }
  if (rects.empty() || !element(1 + rects.size())) return;
  doc_ += "<path" + fill_attr(color) + extra + " d=\"";
  for (const PixelRect& r : rects) {
    doc_ += "M" + num(r.x0) + " " + num(top(r.y1)) + "h" + num(r.x1 - r.x0) + "v" + num(r.y1 - r.y0) + "h" +
            num(r.x0 - r.x1) + "z";
  }
  doc_ += "\"/>\n";
}

void SvgWriter::lines_path(const std::vector<PixelRect>& runs, Rgba8 color) {
  RunSet set = this->runs();
  set.add(runs);
  runs_path(set, color);
}

void SvgWriter::triangles_path(const SceneLayer& layer, const std::string& attrs) {
  std::string d;
  std::size_t n = 0;
  const std::size_t budget = this->budget();
  for (const SceneTriangle& t : layer.triangles) {
    const std::vector<Pixel> c = export_detail::triangle_corners(map_, t);
    const PixelRect box = map_.clip(map_.rect(t.bounds));
    if (box.empty()) continue;
    if (n >= budget) {
      count_ = limit_ + 1;  // more subpaths than the document may still have
      return;
    }
    d += "M" + num(c[0].x) + " " + num(top(c[0].y)) + "L" + num(c[1].x) + " " + num(top(c[1].y)) + "L" +
         num(c[2].x) + " " + num(top(c[2].y)) + "z";
    ++n;
  }
  if (n == 0 || !element(1 + n)) return;
  doc_ += "<path" + attrs + " d=\"" + d + "\"/>\n";
}

/// A `cross` style's diagonals, skipped under kCrossThreshold pixels.
void SvgWriter::cross_path(const SceneLayer& layer) {
  RunSet diagonals = runs();
  for (const db::Rect& r : layer.rects) {
    const PixelRect p = map_.rect(r);
    if (diagonals.full()) break;
    if (p.x1 - p.x0 < export_detail::kCrossThreshold || p.y1 - p.y0 < export_detail::kCrossThreshold) continue;
    diagonals.line(Pixel{p.x0, p.y0}, Pixel{p.x1, p.y1}, layer.style.outline);
    diagonals.line(Pixel{p.x0, p.y1}, Pixel{p.x1, p.y0}, layer.style.outline);
  }
  runs_path(diagonals, export_detail::line_color(layer.style));
}

void SvgWriter::layer(const SceneLayer& layer) {
  doc_ += "<g>\n";
  element();
  const ResolvedStyle& style = layer.style;
  if (export_detail::fills(style)) {
    RunSet fill = runs();
    for (const db::Rect& r : layer.rects) fill.add(map_.rect(r));
    const std::string mask = mask_of(style);
    runs_path(fill, export_detail::fill_color(style), mask);
    triangles_path(layer, fill_attr(export_detail::fill_color(style)) + mask);
  } else if (style.fill == FillKind::cross) {
    cross_path(layer);
  }
  RunSet outline = runs();
  for (const SceneSegment& s : layer.outline) {
    if (outline.full()) break;
    outline.line(map_.point(s.a), map_.point(s.b), style.outline);
  }
  runs_path(outline, export_detail::line_color(style));
  doc_ += "</g>\n";
}

void SvgWriter::label(const SceneLabel& label) {
  doc_ += "<g>\n";
  element();
  const export_detail::LabelLines lines = export_detail::label_lines(map_, label);
  lines_path(lines.runs, export_detail::line_color(label.style));
  lines_path(lines.port_runs, export_detail::line_color(label.port_line_style));
  label_text(label);
  doc_ += "</g>\n";
}

void SvgWriter::label_text(const SceneLabel& label) {
  if (label.text.empty()) return;
  if (label.font_label) {
    font_text(label);
  } else {
    bitmap_text(label);
  }
}

/// DBWdisplay.c: from xlarge down, the first font whose `B` is shorter than
/// the scale in pixels per unit; no text when 3 × the scale does not exceed
/// that height. Returns the font size.
std::optional<std::int64_t> bitmap_size(std::int64_t scale) {
  std::size_t i = kLabelSizes.size();
  while (i > 0 && scale <= kLabelCaps[i - 1] * 65536) --i;
  const std::size_t k = i > 0 ? i - 1 : 0;
  if (3 * scale <= kLabelCaps[k] * 65536) return std::nullopt;
  return kLabelSizes[k];
}

/// Where GrPutText puts a label's text: at the side or corner of the label
/// rectangle named by the justification, TEXTOFFSET pixels away from it.
struct TextAnchor {
  std::int64_t x = 0;
  std::int64_t y = 0;         // y up
  std::string_view anchor;    // text-anchor
  std::string_view baseline;  // dominant-baseline
};

TextAnchor text_anchor(const PixelRect& r, db::Position justification) {
  constexpr std::array<int, 9> kHorizontal = {0, 0, 1, 1, 1, 0, -1, -1, -1};  // GEO_CENTER .. GEO_NORTHWEST
  constexpr std::array<int, 9> kVertical = {0, 1, 1, 0, -1, -1, -1, 0, 1};
  const auto pos = static_cast<std::size_t>(justification >= 0 && justification < 9 ? justification : 0);
  const int hz = kHorizontal[pos];
  const int vt = kVertical[pos];
  TextAnchor a;
  a.x = hz < 0 ? r.x0 - kTextOffset : (hz > 0 ? r.x1 + kTextOffset : (r.x0 + r.x1) / 2);
  a.y = vt > 0 ? r.y1 + kTextOffset : (vt < 0 ? r.y0 - kTextOffset : (r.y0 + r.y1) / 2);
  a.anchor = hz < 0 ? "end" : (hz > 0 ? "start" : "middle");
  a.baseline = vt > 0 ? "auto" : (vt < 0 ? "hanging" : "central");
  return a;
}

void SvgWriter::bitmap_text(const SceneLabel& label) {
  const std::optional<std::int64_t> size = bitmap_size(map_.scale());
  if (!size || !element()) return;
  const TextAnchor a = text_anchor(map_.rect(label.rect), label.justification);
  doc_ += "<text x=\"" + num(a.x) + "\" y=\"" + num(top(a.y)) + "\" font-family=\"" + std::string{kFontFamily} +
          "\" font-size=\"" + num(*size) + "\"" + fill_attr(export_detail::line_color(label.style)) +
          " text-anchor=\"" + std::string{a.anchor} + "\" dominant-baseline=\"" + std::string{a.baseline} + "\">" +
          escape(label.text) + "</text>\n";
}

/// The font-family list of a font label: its font's name first when it is
/// a plain CSS identifier (letters, digits, `_` and `-`, starting with a
/// letter), so no font name can break the attribute or the list.
std::string font_family(const std::string& font_name) {
  const bool plain = !font_name.empty() && std::isalpha(static_cast<unsigned char>(font_name[0])) != 0 &&
                     std::all_of(font_name.begin(), font_name.end(), [](char c) {
                       return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '-';
                     });
  return plain ? font_name + ", " + std::string{kFontFamily} : std::string{kFontFamily};
}

/// A font label's text (Q-MISC-110): on the bottom-left corner of its
/// unrotated text box, turned about the centre of the label rectangle by
/// the label's integer angle and, in [90, 270), about the text box's centre
/// by 180 degrees as the glyphs; at its text height, not under 5 pixels.
void SvgWriter::font_text(const SceneLabel& label) {
  const std::int64_t size = export_detail::font_label_pixels(map_, label);
  if (size < export_detail::kMinGlyphPixels) return;
  if (map_.clip(map_.rect(label.font_bbox)).empty() || !element()) return;
  const export_detail::FontTextPlace p = export_detail::font_text_place(map_, label);
  std::string transform;
  if (p.rotation != 0) {
    transform = " transform=\"rotate(-" + num(p.rotation) + " " + num(p.pivot.x) + " " + num(top(p.pivot.y));
    if (p.flip) {
      transform += ") translate(" + num(p.box.x0 + p.box.x1) + " " + num(top(p.box.y0) + top(p.box.y1)) + ") scale(-1";
    }
    transform += ")\"";
  }
  doc_ += "<text x=\"" + num(p.box.x0) + "\" y=\"" + num(top(p.box.y0)) + "\" font-family=\"" +
          font_family(label.font_name) + "\" font-size=\"" + num(size) + "\"" +
          fill_attr(export_detail::line_color(label.style)) + transform + ">" + escape(label.text) + "</text>\n";
}

/// dbwBBoxFunc: the box, then the definition name centred on the line at
/// 2/3 of its height and the instance id on the line at 1/3 of the height
/// of the box clipped to the window.
void SvgWriter::cell(const SceneCell& cell) {
  const PixelRect r = map_.rect(cell.bbox);
  // Sides outside the window stay one pixel outside it, so they are not drawn.
  const PixelRect s{std::max<std::int64_t>(r.x0, -1), std::max<std::int64_t>(r.y0, -1),
                    std::min(r.x1, map_.width() + 1), std::min(r.y1, map_.height() + 1)};
  if (s.x0 > map_.width() || s.y0 > map_.height() || s.x1 < 0 || s.y1 < 0 || !element()) return;
  const Rgba8 color = export_detail::line_color(cell.style);
  doc_ += "<rect x=\"" + num(s.x0) + "\" y=\"" + num(top(s.y1)) + "\" width=\"" + num(s.x1 - s.x0) + "\" height=\"" +
          num(s.y1 - s.y0) + "\" fill=\"none\" stroke=\"" + hex(color) + "\"/>\n";
  if (r.x1 - r.x0 < kCaptionMinWidth || r.y1 - r.y0 < kCaptionMinHeight) return;
  const std::int64_t cx = (r.x0 + r.x1) / 2;
  caption(cell.name, cx, (r.y0 + 2 * r.y1) / 3, color);
  const std::int64_t y0 = std::max<std::int64_t>(r.y0, 0);
  const std::int64_t y1 = std::min(r.y1, map_.height() - 1);
  caption(cell.id, cx, (2 * y0 + y1) / 3, color);
}

void SvgWriter::caption(const std::string& text, std::int64_t x, std::int64_t y, Rgba8 color) {
  if (text.empty() || !element()) return;
  doc_ += "<text x=\"" + num(x) + "\" y=\"" + num(top(y)) + "\" font-family=\"" + std::string{kFontFamily} +
          "\" font-size=\"" + num(kCaptionSize) + "\"" + fill_attr(color) +
          " text-anchor=\"middle\" dominant-baseline=\"central\">" + escape(text) + "</text>\n";
}

}  // namespace

ExportOptions window_export_options(const view::ViewMapping& mapping) noexcept {
  ExportOptions options;
  // In 64 bits and clamped: a crafted screen area must not overflow (an
  // inverted one gives a size that is not positive, DISPLAY-EXPORT-001).
  const auto side = [](std::int32_t lo, std::int32_t hi) {
    const std::int64_t n = std::int64_t{hi} - std::int64_t{lo} + 1;
    return static_cast<int>(std::clamp<std::int64_t>(n, 0, std::numeric_limits<int>::max()));
  };
  options.width = side(mapping.screen.x0, mapping.screen.x1);
  options.height = side(mapping.screen.y0, mapping.screen.y1);
  options.view = mapping;
  return options;
}

diag::Status export_svg(const LayoutScene& scene, const ExportOptions& options, std::ostream& out) {
  if (options.width < 1 || options.height < 1 || options.width > kMaxSvgSide || options.height > kMaxSvgSide) {
    return diag::make(codes::kExportSize, "SVG export size " + std::to_string(options.width) + " x " +
                                              std::to_string(options.height) + " is outside 1.." +
                                              std::to_string(kMaxSvgSide) + " pixels per side; nothing written");
  }
  const PixelMap map(scene, options);
  const std::size_t limit = std::min(options.max_elements, kMaxSvgElements);
  SvgWriter writer(map, limit);
  writer.write(scene, export_detail::background_color(scene, options));
  if (writer.over()) {
    return diag::make(codes::kExportElements, "SVG export would have more than " + std::to_string(limit) +
                                                  " elements; nothing written");
  }
  out.write(writer.document().data(), static_cast<std::streamsize>(writer.document().size()));
  return diag::Done{};
}

}  // namespace hefesto::display
