// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The pure parts of the native density rules (design D9): layer
// expressions, window placement (the IHP backup windows: IHP-Open-PDK
// 5e6d592e density.drc:438-530, rule values only), boundary selection
// (density.drc:543-602) and the global-rule arithmetic.
//
// Owner: RULES.

#include "hefesto/tapeout/fill/density/rules.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <variant>

#include "hefesto/db/property.hpp"
#include "hefesto/tapeout/fill/codes.hpp"

namespace hefesto::tapeout::fill {

namespace {

// ---- the expression reader ------------------------------------------------

class ExpressionReader {
 public:
  explicit ExpressionReader(std::string_view text) : text_(text) {}

  diag::Outcome<std::vector<LayerTerm>> read() {
    std::vector<LayerTerm> terms;
    bool subtract = false;
    for (;;) {
      spaces();
      LayerTerm term;
      term.subtract = subtract;
      if (!read_term(term)) {
        return problem("expected a layer name or L/D");
      }
      terms.push_back(std::move(term));
      spaces();
      if (pos_ == text_.size()) {
        return terms;
      }
      if (peek() != '+' && peek() != '-') {
        return problem("expected + or -");
      }
      subtract = peek() == '-';
      ++pos_;
    }
  }

 private:
  [[nodiscard]] char peek() const { return pos_ < text_.size() ? text_[pos_] : '\0'; }
  static bool digit(char c) { return c >= '0' && c <= '9'; }
  static bool name_char(char c) {
    return digit(c) || c == '_' || c == '.' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
  }

  diag::Diagnostic problem(std::string_view what) const {
    return diag::make(codes::kInvalidRuleFile, "layer expression '" + std::string{text_} + "': " +
                                                   std::string{what} + " at offset " + std::to_string(pos_));
  }

  void spaces() {
    while (peek() == ' ') {
      ++pos_;
    }
  }

  bool read_term(LayerTerm& term) {
    if (digit(peek())) {
      return read_gds(term);
    }
    const std::size_t start = pos_;
    while (name_char(peek())) {
      ++pos_;
    }
    term.name = std::string{text_.substr(start, pos_ - start)};
    return !term.name.empty();
  }

  bool number(int& out) {
    const std::size_t start = pos_;
    long value = 0;
    while (digit(peek()) && pos_ - start < 6) {
      value = value * 10 + (peek() - '0');
      ++pos_;
    }
    out = static_cast<int>(value);
    return pos_ > start && value <= 65535 && !digit(peek());
  }

  bool read_gds(LayerTerm& term) {
    if (!number(term.layer) || peek() != '/') {
      return false;
    }
    do {
      ++pos_;  // the '/' or ','
      DatatypeRange range;
      if (!read_range(range)) {
        return false;
      }
      term.datatypes.push_back(range);
    } while (peek() == ',');
    return true;
  }

  bool read_range(DatatypeRange& range) {
    if (!number(range.low)) {
      return false;
    }
    range.high = range.low;
    if (peek() != '-' || pos_ + 1 >= text_.size() || (text_[pos_ + 1] != '*' && !digit(text_[pos_ + 1]))) {
      return true;  // a '-' followed by a term is the next operator
    }
    ++pos_;
    if (peek() == '*') {
      ++pos_;
      range.high = -1;
      return true;
    }
    return number(range.high) && range.high >= range.low;
  }

  std::string_view text_;
  std::size_t pos_ = 0;
};

std::size_t index_of(const std::vector<db::Coord>& lines, db::Coord v) {
  return static_cast<std::size_t>(std::lower_bound(lines.begin(), lines.end(), v) - lines.begin());
}

std::int64_t rect_area(const db::Rect& r) noexcept { return r.width() * r.height(); }

bool ihp_rule_set(const RuleSet& rules) {
  return std::any_of(rules.pdks.begin(), rules.pdks.end(),
                     [](const std::string& pdk) { return pdk.rfind("ihp-", 0) == 0; });
}

}  // namespace

// ---- layer expressions ------------------------------------------------------

bool LayerTerm::matches(int gds_layer, int datatype) const noexcept {
  if (!is_gds() || gds_layer != layer) {
    return false;
  }
  return std::any_of(datatypes.begin(), datatypes.end(), [&](const DatatypeRange& r) { return r.contains(datatype); });
}

diag::Outcome<std::vector<LayerTerm>> parse_layer_expression(std::string_view expr) {
  return ExpressionReader(expr).read();
}

std::vector<std::vector<std::size_t>> resolve_terms(const std::vector<LayerTerm>& terms,
                                                    const mask::OutputStyle& style) {
  std::vector<std::vector<std::size_t>> out(terms.size());
  for (std::size_t t = 0; t < terms.size(); ++t) {
    for (std::size_t i = 0; i < style.layers.size(); ++i) {
      const mask::OutputLayer& layer = style.layers[i];
      const bool by_name = !terms[t].is_gds() && layer.name == terms[t].name;
      const bool by_gds = terms[t].is_gds() && !layer.temporary && layer.gds &&
                          terms[t].matches(layer.gds->layer, layer.gds->datatype);
      if (by_name || by_gds) {
        out[t].push_back(i);
      }
    }
  }
  return out;
}

// ---- windows ------------------------------------------------------------------

std::vector<db::Coord> axis_origins(db::Coord lo, db::Coord hi, db::Coord size, db::Coord step, bool backup) {
  std::vector<db::Coord> out;
  if (hi <= lo || size <= 0 || step <= 0) {
    return out;
  }
  const std::int64_t extent = std::int64_t{hi} - lo;
  if (extent <= size) {
    out.push_back(lo);
    return out;
  }
  const std::int64_t whole = (extent - size) / step + 1;
  out.reserve(static_cast<std::size_t>(whole) + 1);
  for (std::int64_t i = 0; i < whole; ++i) {
    out.push_back(static_cast<db::Coord>(lo + i * step));
  }
  if (backup && std::int64_t{out.back()} + size < hi) {
    out.push_back(hi - size);
  }
  return out;
}

std::vector<db::Point> window_origins(const db::Rect& region, db::Coord size, db::Coord step, BackupEdges backup) {
  const std::vector<db::Coord> xs = axis_origins(region.x0, region.x1, size, step, backup.right);
  const std::vector<db::Coord> ys = axis_origins(region.y0, region.y1, size, step, backup.top);
  std::vector<db::Point> out;
  out.reserve(xs.size() * ys.size());
  for (const db::Coord y : ys) {
    for (const db::Coord x : xs) {
      out.push_back(db::Point{x, y});
    }
  }
  return out;
}

std::vector<db::Coord> window_edges(const std::vector<db::Coord>& origins, db::Coord size, db::Coord hi) {
  std::vector<db::Coord> out;
  out.reserve(origins.size() * 2);
  for (const db::Coord o : origins) {
    out.push_back(o);
    out.push_back(static_cast<db::Coord>(std::min<std::int64_t>(std::int64_t{o} + size, hi)));
  }
  return out;
}

bool deck_skips_first_window(const RuleSet& rules, const db::Rect& region, db::Coord size, db::Coord step) {
  if (!ihp_rule_set(rules)) {
    return false;
  }
  const std::size_t base_x = axis_origins(region.x0, region.x1, size, step, false).size();
  const std::size_t base_y = axis_origins(region.y0, region.y1, size, step, false).size();
  const std::size_t all_x = axis_origins(region.x0, region.x1, size, step, true).size();
  const std::size_t all_y = axis_origins(region.y0, region.y1, size, step, true).size();
  return base_x == 1 && base_y == 1 && all_x + all_y > 2;
}

// ---- AreaGrid -----------------------------------------------------------------

namespace {

/// ∫ (clamp(f(x), lo, hi) - lo) dx over [a, b] for f(x) = y0 + slope * (x - x0):
/// the area under the line inside the band [lo, hi]. The clamp's corners are
/// break points, so each piece is a trapezoid.
double area_below(double a, double b, double x0, double y0, double slope, double lo, double hi) {
  std::vector<double> points{a, b};
  if (slope != 0.0) {
    for (const double level : {lo, hi}) {
      const double x = x0 + (level - y0) / slope;
      if (x > a && x < b) {
        points.push_back(x);
      }
    }
  }
  std::sort(points.begin(), points.end());
  const auto height = [&](double x) { return std::clamp(y0 + slope * (x - x0), lo, hi) - lo; };
  double total = 0.0;
  for (std::size_t i = 0; i + 1 < points.size(); ++i) {
    total += (height(points[i]) + height(points[i + 1])) * (points[i + 1] - points[i]) / 2.0;
  }
  return total;
}

/// The part of the triangle of `tile` (right side of `diagonal` when
/// `right_side`) inside `cell`. `\` (nw_se) runs from the top-left corner
/// to the bottom-right one and its right side is above it; `/` (ne_sw)
/// runs from the bottom-left corner to the top-right one and its right
/// side is below it (db::Plane::type_at).
double triangle_in(const db::Rect& tile, db::Diagonal diagonal, bool right_side, const db::Rect& cell) {
  const double a = std::max(tile.x0, cell.x0);
  const double b = std::min(tile.x1, cell.x1);
  const double lo = std::max(tile.y0, cell.y0);
  const double hi = std::min(tile.y1, cell.y1);
  if (b <= a || hi <= lo) {
    return 0.0;
  }
  const double slope = static_cast<double>(tile.height()) / static_cast<double>(tile.width());
  const bool nw_se = diagonal == db::Diagonal::nw_se;
  const double below = nw_se ? area_below(a, b, tile.x0, tile.y1, -slope, lo, hi)
                             : area_below(a, b, tile.x0, tile.y0, slope, lo, hi);
  const bool above = nw_se == right_side;
  return above ? (b - a) * (hi - lo) - below : below;
}

}  // namespace

AreaGrid::AreaGrid(std::vector<db::Coord> xs, std::vector<db::Coord> ys) : xs_(std::move(xs)), ys_(std::move(ys)) {
  for (std::vector<db::Coord>* lines : {&xs_, &ys_}) {
    std::sort(lines->begin(), lines->end());
    lines->erase(std::unique(lines->begin(), lines->end()), lines->end());
  }
  nx_ = xs_.size() > 1 ? xs_.size() - 1 : 0;
  ny_ = ys_.size() > 1 ? ys_.size() - 1 : 0;
  sums_.assign(nx_ * ny_, 0);
  triangles_.assign(nx_ * ny_, 0.0);
}

std::optional<AreaGrid::Span> AreaGrid::span_of(const db::Rect& rect) const {
  if (finished_ || nx_ == 0 || ny_ == 0) {
    return std::nullopt;
  }
  const db::Rect r{std::max(rect.x0, xs_.front()), std::max(rect.y0, ys_.front()), std::min(rect.x1, xs_.back()),
                   std::min(rect.y1, ys_.back())};
  if (r.x1 <= r.x0 || r.y1 <= r.y0) {
    return std::nullopt;
  }
  return Span{r, index_of(xs_, r.x0 + 1) - 1, index_of(xs_, r.x1), index_of(ys_, r.y0 + 1) - 1, index_of(ys_, r.y1)};
}

void AreaGrid::add_row(const db::Rect& r, std::size_t iy, std::size_t ix0, std::size_t ix1) {
  const std::int64_t cy0 = std::max<std::int64_t>(r.y0, ys_[iy]);
  const std::int64_t cy1 = std::min<std::int64_t>(r.y1, ys_[iy + 1]);
  for (std::size_t ix = ix0; ix < ix1; ++ix) {
    const std::int64_t cx0 = std::max<std::int64_t>(r.x0, xs_[ix]);
    const std::int64_t cx1 = std::min<std::int64_t>(r.x1, xs_[ix + 1]);
    sums_[cell(ix, iy)] += 2 * (cx1 - cx0) * (cy1 - cy0);
  }
}

void AreaGrid::add(const db::Rect& rect) {
  if (const auto s = span_of(rect)) {
    for (std::size_t iy = s->y0; iy < s->y1; ++iy) {
      add_row(s->clipped, iy, s->x0, s->x1);
    }
  }
}

void AreaGrid::add_triangle(const db::Rect& tile, db::Diagonal diagonal, bool right_side) {
  const auto s = span_of(tile);
  if (!s) {
    return;
  }
  for (std::size_t iy = s->y0; iy < s->y1; ++iy) {
    for (std::size_t ix = s->x0; ix < s->x1; ++ix) {
      const db::Rect c{xs_[ix], ys_[iy], xs_[ix + 1], ys_[iy + 1]};
      triangles_[cell(ix, iy)] += triangle_in(tile, diagonal, right_side, c);
    }
  }
}

void AreaGrid::add(const db::TileView& tile) {
  if (tile.split) {
    add_triangle(tile.area, tile.diagonal, tile.right_side);
  } else {
    add(tile.area);
  }
}

void AreaGrid::finish() {
  if (finished_) {
    return;
  }
  const std::size_t w = nx_ + 1;
  std::vector<std::int64_t> prefix(w * (ny_ + 1), 0);
  std::vector<double> tri_prefix(w * (ny_ + 1), 0.0);
  for (std::size_t iy = 0; iy < ny_; ++iy) {
    for (std::size_t ix = 0; ix < nx_; ++ix) {
      const std::size_t at = (iy + 1) * w + ix + 1;
      prefix[at] = sums_[cell(ix, iy)] + prefix[at - w] + prefix[at - 1] - prefix[at - w - 1];
      tri_prefix[at] = triangles_[cell(ix, iy)] + tri_prefix[at - w] + tri_prefix[at - 1] - tri_prefix[at - w - 1];
    }
  }
  sums_ = std::move(prefix);
  triangles_ = std::move(tri_prefix);
  finished_ = true;
}

double AreaGrid::area(const db::Rect& area) const {
  if (!finished_) {
    return 0.0;
  }
  const std::size_t ix0 = index_of(xs_, area.x0);
  const std::size_t ix1 = index_of(xs_, area.x1);
  const std::size_t iy0 = index_of(ys_, area.y0);
  const std::size_t iy1 = index_of(ys_, area.y1);
  const bool on_grid = ix1 < xs_.size() && iy1 < ys_.size() && xs_[ix0] == area.x0 && xs_[ix1] == area.x1 &&
                       ys_[iy0] == area.y0 && ys_[iy1] == area.y1;
  if (!on_grid || ix1 <= ix0 || iy1 <= iy0) {
    return 0.0;
  }
  const std::size_t w = nx_ + 1;
  const auto under = [&](const auto& sums) {
    return sums[iy1 * w + ix1] - sums[iy0 * w + ix1] - sums[iy1 * w + ix0] + sums[iy0 * w + ix0];
  };
  return static_cast<double>(under(sums_)) / 2.0 + under(triangles_);
}

// ---- boundary -------------------------------------------------------------------

std::optional<db::Rect> fixed_bbox(const db::CellDef& top) {
  const db::PropertyValue* value = top.properties().find("FIXED_BBOX");
  if (value == nullptr) {
    return std::nullopt;
  }
  const auto* dims = std::get_if<db::DimensionList>(value);
  if (dims == nullptr || dims->values.size() < 4) {
    return std::nullopt;
  }
  const auto& v = dims->values;
  return db::Rect{v[0], v[1], v[2], v[3]};
}

namespace {

// TAPEOUT-DENSITY-004 when the two IHP boundary layers both exist and differ.
void check_ihp_layers(const RuleSet& rules, const BoundaryBoxes& boxes, const db::Rect& first, Boundary& out) {
  if (!ihp_rule_set(rules) || rules.boundary.size() < 2) {
    return;
  }
  const std::optional<db::Rect> second = boxes(rules.boundary[1]);
  if (second && rect_area(*second) != rect_area(first)) {
    out.notes.push_back(diag::make(codes::kIhpBoundaryMismatch,
                                   "The IHP boundary layers " + rules.boundary[0].name + " and " +
                                       rules.boundary[1].name + " differ (prBoundary and EdgeSeal differ); " +
                                       rules.boundary[0].name + " is used."));
  }
}

}  // namespace

Boundary select_boundary(const db::CellDef& top, const RuleSet& rules, const BoundaryBoxes& boxes) {
  Boundary out;
  for (std::size_t i = 0; i < rules.boundary.size(); ++i) {
    const std::optional<db::Rect> box = boxes ? boxes(rules.boundary[i]) : std::nullopt;
    if (!box) {
      continue;
    }
    out.box = *box;
    out.source = rules.boundary[i].name;
    if (i == 0) {
      check_ihp_layers(rules, boxes, *box, out);
    }
    return out;
  }
  const std::optional<db::Rect> fixed = fixed_bbox(top);
  out.box = fixed ? *fixed : top.bbox();
  out.source = fixed ? "FIXED_BBOX" : "bbox";
  std::string names;
  for (const BoundaryLayer& layer : rules.boundary) {
    names += (names.empty() ? "" : ", ") + layer.name;
  }
  out.notes.push_back(diag::make(codes::kBoundaryFallback,
                                 "No density boundary layer" + (names.empty() ? std::string{} : " (" + names + ")") +
                                     "; the top cell's " + (fixed ? "FIXED_BBOX" : "bounding box") + " is used."));
  return out;
}

// ---- arithmetic -------------------------------------------------------------------

bool within_bounds(const DensityRule& rule, double value) noexcept {
  if (rule.exclusive && ((rule.min && value == *rule.min) || (rule.max && value == *rule.max))) {
    return false;  // Q-TAPEOUT-341
  }
  return !(rule.min && value < *rule.min) && !(rule.max && value > *rule.max);
}

GlobalValue global_value(const DensityRule& rule, double merged, double unmerged, double region_area) noexcept {
  GlobalValue out;
  if (region_area <= 0.0) {
    return out;
  }
  out.value = merged / region_area;
  out.pass = within_bounds(rule, out.value);
  const double u = unmerged / region_area;
  if (std::abs(u - out.value) > 1e-12) {
    out.unmerged = u;
    out.unmerged_changes_verdict = within_bounds(rule, u) != out.pass;
  }
  return out;
}

}  // namespace hefesto::tapeout::fill
