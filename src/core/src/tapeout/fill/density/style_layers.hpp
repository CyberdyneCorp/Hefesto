// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The layers a layout writes with the session's current output style, as
// the native density rules and the native fill read them (design D8, D9;
// Q-TAPEOUT-236): GDS pairs and layer expressions are resolved against the
// style, generated flat over an area of the top cell, and merged. Shared by
// density/check.cpp and native/native.cpp; private to fill/.
//
// Owner: RULES.

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "hefesto/db/cell.hpp"
#include "hefesto/db/geometry.hpp"
#include "hefesto/mask/gen/context.hpp"
#include "hefesto/mask/gen/generate.hpp"
#include "hefesto/mask/plane/plane.hpp"
#include "hefesto/mask/style/style.hpp"
#include "hefesto/tapeout/fill/density/rules.hpp"
#include "hefesto/tapeout/fill/recipe/recipe.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::tapeout::fill::detail {

/// Mask units are internal units times the style's scale factor; one mask
/// unit is 10 nm / expander (centimicrons, or finer with `units`).
struct StyleUnits {
  std::int64_t scale = 1;
  double nm_per_mask = 10.0;

  explicit StyleUnits(const mask::OutputStyle& style);

  [[nodiscard]] double nm_per_internal() const { return nm_per_mask * static_cast<double>(scale); }
  [[nodiscard]] db::Coord to_mask(Nm nm) const;
  [[nodiscard]] db::Rect to_mask(const db::Rect& internal) const;
  [[nodiscard]] db::Rect to_internal(const db::Rect& mask) const;
  /// The smallest internal rectangle that covers `mask`.
  [[nodiscard]] db::Rect to_internal_outward(const db::Rect& mask) const;
  [[nodiscard]] Nm to_nm(std::int64_t mask) const;
};

/// A layer expression with the style layers each term selects.
struct ResolvedExpression {
  std::vector<LayerTerm> terms;
  std::vector<std::vector<std::size_t>> layers;  // per term
};

class StyleLayers {
 public:
  /// `style` must be the session's current output style; `top` is the cell
  /// whose flattened contents are generated.
  StyleLayers(const editor::EditorState& editor, std::shared_ptr<const mask::OutputStyle> style,
              const db::CellDef& top, bool magic_compat);

  [[nodiscard]] const StyleUnits& units() const noexcept { return units_; }
  [[nodiscard]] const mask::OutputStyle& style() const noexcept { return *style_; }

  /// A flag per style layer, none set.
  [[nodiscard]] std::vector<bool> none() const { return std::vector<bool>(style_->layers.size(), false); }
  /// Sets the flag of every non-temporary layer written to `gds`; false when there is none.
  bool select(GdsPair gds, std::vector<bool>& wanted) const;
  /// Sets the flags of every layer `expression` selects.
  static void select(const ResolvedExpression& expression, std::vector<bool>& wanted);

  /// The wanted layers' planes, generated flat over `area` (internal
  /// units); empty when nothing is wanted or the area is.
  [[nodiscard]] mask::LayerPlanes generate(const std::vector<bool>& wanted, const db::Rect& area);

  /// The bounding box (internal units) of what the top writes on `layer`.
  [[nodiscard]] std::optional<db::Rect> boundary_box(const BoundaryLayer& layer);

 private:
  std::shared_ptr<const mask::OutputStyle> style_;
  StyleUnits units_;
  mask::GenerationSource source_;
  mask::GenerationContext ctx_;
  const db::CellDef& top_;
};

/// The expression's terms applied left to right to `merged`.
void merge_expression(const ResolvedExpression& expression, const mask::LayerPlanes& planes, mask::MaskPlane& merged);

}  // namespace hefesto::tapeout::fill::detail
