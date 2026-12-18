// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The PostScript writer's parts (private to plot/ps; the unit tests include
// it): the state of Magic's PlotPS (current line width, the rectangle merge
// buffer, the line buffer), the paint, cell-outline and label passes, the
// GrClipTriangle port, and the compatibility branch points of design D5:
//   plot::ps::emit_outline_rect  Q-MISC-41 (ON: lower-left corner inside the
//                                area; OFF: any overlap)
//   plot::ps::label_overhang     Q-MISC-43 (ON: Magic's mixed coordinates;
//                                OFF: relative coordinates)
// and two branch points of Magic behaviour no decision row covers (reported
// to the user as proposed rows):
//   plot::ps::fonts_match        ON: Magic's Match (csh pattern); OFF: equal
//   plot::ps::swap_line_ends     ON: Magic swaps the ends through a float;
//                                OFF: exact
// (Magic ref: plot/plotPS.c:336-1334, graphics/grClip.c:1155-1395)
//
// Owner: PS.

#pragma once

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <functional>
#include <ostream>
#include <string_view>

#include "hefesto/connect/tree.hpp"
#include "hefesto/db/geometry.hpp"
#include "hefesto/db/label.hpp"
#include "hefesto/db/plane.hpp"
#include "hefesto/plot/cmd/commands.hpp"
#include "hefesto/plot/params/params.hpp"
#include "hefesto/plot/tech/plot_tech.hpp"

namespace hefesto::plot::ps {

/// Line widths (plotPS.c PS_THIN, PS_MEDIUM, PS_THICK).
enum class LineWidth : std::uint8_t { thin = 1, medium = 2, thick = 3 };

/// The polygon GrClipTriangle gives: up to 5 points.
struct Polygon {
  std::array<db::Point, 5> points{};
  int count = 0;
};

/// GrClipTriangle(r, c, TRUE, dinfo): the triangle `side` of `r` clipped to
/// `clip`, as a 0- to 5-point polygon in Magic's point order.
[[nodiscard]] Polygon clip_triangle(const db::Rect& r, const db::Rect& clip, const db::TriangleSide& side);

/// A label's anchor relative to the area origin and its PostScript
/// justification code (plotPSLabelPosition).
struct LabelAnchor {
  int x = 0;
  int y = 0;
  int code = 5;
};

/// The label margins in points (plotPSLabelBounds's xnmargin, ynmargin,
/// xpmargin, ypmargin).
struct Margins {
  std::int64_t nx = 0;
  std::int64_t ny = 0;
  std::int64_t px = 0;
  std::int64_t py = 0;
};

/// plotPSLabelPosition for a label already in root coordinates.
[[nodiscard]] LabelAnchor label_anchor(const db::Rect& root_rect, db::Position justification, const db::Rect& area,
                                       int delta);

/// plotPSLabelBounds: widens `margins` by one label (`text_length`
/// unescaped characters). Q-MISC-43 branch point: with `magic_compat` the
/// right/top/left/bottom bounds subtract the absolute area corners from the
/// relative anchor, as Magic; without, the area's width and height and 0.
void label_overhang(const LabelAnchor& anchor, std::size_t text_length, const db::Rect& area, float scale,
                    int delta, int label_size, bool magic_compat, Margins& margins);

/// Magic's Match(pattern, string) (utils/match.c, csh patterns `*`, `?`,
/// `[...]`, `\`) with `magic_compat`; plain equality without.
[[nodiscard]] bool fonts_match(std::string_view pattern, std::string_view font, bool magic_compat);

/// Swaps the ends of a segment (plotPSLine, when y2 < y1). Branch point
/// without a decision row: with `magic_compat` the values go through a
/// float, as Magic's `float tmp` does (coordinates beyond 2^24 round to the
/// float grid); without, the swap is exact.
/// The float goes back through trunc_float, so ends past the int range
/// saturate instead of overflowing.
void swap_line_ends(int& x1, int& y1, int& x2, int& y2, bool magic_compat);

/// C's float-to-int truncation, saturated at the int range (NaN gives 0):
/// the conversion is undefined outside it.
[[nodiscard]] int trunc_float(float value) noexcept;

/// The writer state of one plot.
class Writer {
 public:
  Writer(std::ostream& out, const Region& region, const Params& params, const PlotContext& context, int delta);

  /// The paint of one style (plotPSPaint over DBTreeSrTiles), then the
  /// flush and reset of both buffers.
  void paint_style(const PsStyle& style);
  /// Unexpanded-subcell outlines (plotPSCell over DBTreeSrCells).
  void cell_outlines();
  /// Label markers, `grestore`, `f1 0 setgray`, then the label texts.
  void labels();

  /// plotPSRect, the outline-rectangle rule (Q-MISC-41 branch point):
  /// `fill` kPsCross writes `mx`, kPsSolid `ms`, anything else `mr`.
  void emit_outline_rect(const db::Rect& root_rect, int fill);
  /// plotPSLine: a segment in root coordinates into the line buffer.
  void line(db::Point p1, db::Point p2);
  void flush_line();
  /// Extends the buffered line by the segment (relative to the area origin,
  /// ends ordered) when they continue each other; false otherwise.
  bool merge_line(int x1, int y1, int x2, int y2);
  void flush_rect(int fill);
  void reset();
  void set_width(LineWidth width);

 private:
  void paint_tile(const connect::TreeTile& t);
  void paint_triangle(const connect::TreeTile& t, const db::Rect& root);
  void paint_rect(db::Rect root);
  void boundaries(const connect::TreeTile& t);
  void boundary_side(const connect::TreeTile& t, db::Side side);
  void cell_outline(const db::CellUse& use, std::int32_t x, std::int32_t y, const db::Transform& to_root);
  void label_marker(const db::Rect& root_rect);
  void label_text(const db::Label& label);

  /// Writes `values` separated by spaces, then `suffix` (at most 8
  /// characters), in one write: the paint lines are most of a plot, and
  /// std::to_chars prints integers exactly as `<<` does (task 14.1).
  template <typename... Ints>
  void emit(std::string_view suffix, Ints... values) {
    emit_after({}, suffix, values...);
  }

  /// A text line: `head`, `text`, `)`, then each of `values` after a space
  /// and `suffix`, in three writes instead of one `<<` per piece (labels
  /// are most of a label-heavy plot).
  template <typename... Ints>
  void emit_text(std::string_view head, std::string_view text, std::string_view suffix, Ints... values) {
    out_.write(head.data(), static_cast<std::streamsize>(head.size()));
    out_.write(text.data(), static_cast<std::streamsize>(text.size()));
    emit_after(")", suffix, values...);
  }

  /// `prefix` (at most 8 characters), `values` separated by spaces (and
  /// from a non-empty prefix), then `suffix` (at most 8), in one write.
  template <typename... Ints>
  void emit_after(std::string_view prefix, std::string_view suffix, Ints... values) {
    constexpr std::size_t kIntChars = 24;
    constexpr std::size_t kAffixChars = 8;
    std::array<char, (kIntChars * sizeof...(Ints)) + (2 * kAffixChars)> buffer{};
    // Indices rather than a moving pointer: GCC 14's -Wstringop-overflow
    // misreads the pointer form.
    std::size_t n = std::min(prefix.size(), kAffixChars);
    std::copy_n(prefix.data(), n, buffer.data());
    const auto put = [&](auto value) {
      if (n != 0 && n < buffer.size()) {
        buffer[n++] = ' ';
      }
      n = static_cast<std::size_t>(std::to_chars(buffer.data() + n, buffer.data() + buffer.size(), value).ptr -
                                   buffer.data());
    };
    (put(values), ...);
    const std::size_t k = std::min(suffix.size(), buffer.size() - n);
    std::copy_n(suffix.data(), k, buffer.data() + n);
    n += k;
    out_.write(buffer.data(), static_cast<std::streamsize>(n));
  }

  std::ostream& out_;
  const Region& region_;
  const Params& params_;
  bool magic_compat_ = true;
  db::Rect bbox_;
  int delta_ = 1;
  LineWidth width_ = LineWidth::medium;
  tech::TypeMask mask_;
  const PsStyle* style_ = nullptr;
  int curx1_ = -2, curx2_ = -2, cury1_ = -2, cury2_ = -2;
  int curxbot_ = -2, curybot_ = -2, curwidth_ = -2, curheight_ = -2;
};

/// The label offset d (plotPS.c `delta`): max(router metal width, poly
/// width) / 8, at least 1.
[[nodiscard]] int label_delta(int router_width) noexcept;

/// Visits the labels a plot of `region` draws (DBTreeSrLabels with the
/// plotted types and space, TF_LABEL_ATTACH), in root coordinates.
void for_each_label(const Region& region, bool magic_compat, const std::function<void(const db::Label&)>& visit);

/// The embedded prologue assets/plot/magicps.pro (generated at build time).
[[nodiscard]] std::string_view prologue() noexcept;

}  // namespace hefesto::plot::ps
