// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Generation of a style's layers for the native density rules and the
// native fill (see style_layers.hpp).
//
// Owner: RULES.

#include "tapeout/fill/density/style_layers.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <utility>

#include "hefesto/editor/editor_state.hpp"
#include "hefesto/tapeout/fill/density/coverage.hpp"

namespace hefesto::tapeout::fill::detail {

namespace {

std::string join_names(const mask::OutputStyle& style, const std::vector<bool>& wanted) {
  std::set<std::string> names;
  for (std::size_t i = 0; i < wanted.size(); ++i) {
    if (wanted[i]) {
      names.insert(style.layers[i].name);
    }
  }
  std::string out;
  for (const std::string& n : names) {
    out += (out.empty() ? "" : ",") + n;
  }
  return out;
}

std::int64_t floor_div(std::int64_t a, std::int64_t b) { return a / b - (a % b != 0 && a < 0 ? 1 : 0); }

bool empty_area(const db::Rect& r) { return r.x1 <= r.x0 || r.y1 <= r.y0; }

}  // namespace

StyleUnits::StyleUnits(const mask::OutputStyle& style)
    : scale(std::max<std::int64_t>(style.scale.scale_factor, 1)),
      nm_per_mask(10.0 / static_cast<double>(std::max(style.scale.expander, 1))) {}

db::Coord StyleUnits::to_mask(Nm nm) const {
  return static_cast<db::Coord>(std::llround(static_cast<double>(nm) / nm_per_mask));
}

db::Rect StyleUnits::to_mask(const db::Rect& r) const {
  return db::Rect{static_cast<db::Coord>(r.x0 * scale), static_cast<db::Coord>(r.y0 * scale),
                  static_cast<db::Coord>(r.x1 * scale), static_cast<db::Coord>(r.y1 * scale)};
}

db::Rect StyleUnits::to_internal(const db::Rect& r) const {
  const auto down = [this](std::int64_t v) { return static_cast<db::Coord>(v / scale); };
  return db::Rect{down(r.x0), down(r.y0), down(r.x1), down(r.y1)};
}

db::Rect StyleUnits::to_internal_outward(const db::Rect& r) const {
  const auto low = [this](std::int64_t v) { return static_cast<db::Coord>(floor_div(v, scale)); };
  const auto high = [this](std::int64_t v) { return static_cast<db::Coord>(-floor_div(-v, scale)); };
  return db::Rect{low(r.x0), low(r.y0), high(r.x1), high(r.y1)};
}

Nm StyleUnits::to_nm(std::int64_t mask) const { return std::llround(static_cast<double>(mask) * nm_per_mask); }

StyleLayers::StyleLayers(const editor::EditorState& editor, std::shared_ptr<const mask::OutputStyle> style,
                         const db::CellDef& top, bool magic_compat)
    : style_(std::move(style)), units_(*style_), source_(coverage_source(editor, magic_compat)), top_(top) {}

bool StyleLayers::select(GdsPair gds, std::vector<bool>& wanted) const {
  bool found = false;
  for (std::size_t i = 0; i < style_->layers.size(); ++i) {
    const mask::OutputLayer& l = style_->layers[i];
    if (!l.temporary && l.gds && l.gds->layer == gds.layer && l.gds->datatype == gds.datatype) {
      wanted[i] = true;
      found = true;
    }
  }
  return found;
}

void StyleLayers::select(const ResolvedExpression& expression, std::vector<bool>& wanted) {
  for (const auto& term : expression.layers) {
    for (const std::size_t i : term) {
      wanted[i] = true;
    }
  }
}

mask::LayerPlanes StyleLayers::generate(const std::vector<bool>& wanted, const db::Rect& area) {
  const std::string names = join_names(*style_, wanted);
  if (names.empty() || empty_area(area)) {
    return {};
  }
  diag::Outcome<mask::LayerSelection> sel = mask::select_layers(*style_, names);
  if (!sel.ok()) {
    return {};
  }
  mask::GenerateOptions options;
  options.layers = sel.value().depend;
  options.report_errors = false;
  return mask::generate_flat(source_, top_, area, *style_, ctx_, options);
}

std::optional<db::Rect> StyleLayers::boundary_box(const BoundaryLayer& layer) {
  std::vector<bool> wanted = none();
  if (!select(layer.gds, wanted)) {
    return std::nullopt;
  }
  db::Rect area = top_.bbox();
  if (const std::optional<db::Rect> fixed = fixed_bbox(top_)) {
    area = db::include(area, *fixed);
  }
  const mask::LayerPlanes planes = generate(wanted, area);
  std::optional<db::Rect> box;
  for (std::size_t i = 0; i < planes.size(); ++i) {
    if (!wanted[i] || planes[i] == nullptr) {
      continue;
    }
    for (const db::Rect& r : planes[i]->solid_rects()) {
      box = box ? db::include(*box, r) : r;
    }
  }
  return box ? std::optional{units_.to_internal(*box)} : std::nullopt;
}

void merge_expression(const ResolvedExpression& expression, const mask::LayerPlanes& planes,
                      mask::MaskPlane& merged) {
  for (std::size_t t = 0; t < expression.terms.size(); ++t) {
    for (const std::size_t i : expression.layers[t]) {
      if (planes[i] != nullptr) {
        (void)(expression.terms[t].subtract ? merged.subtract(*planes[i]) : merged.unite(*planes[i]));
      }
    }
  }
}

}  // namespace hefesto::tapeout::fill::detail
