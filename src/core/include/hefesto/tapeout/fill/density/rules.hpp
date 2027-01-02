// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Density rule sets, the native part (capability tapeout-fill-and-density,
// requirements "Density rule sets", "Density boundary selection", "KLayout
// density decks"; openspec/changes/m13-tapeout-fill design D9 and "Area
// contracts" RULES):
// - layer expressions: style layer names or GDS terms `L/D` (datatype lists
//   and ranges) joined by `+` and `-`; a GDS term selects the layers of the
//   session's current output style written to those GDS numbers, so a rule
//   measures what the layout writes to GDS (Q-TAPEOUT-136);
// - window placement: windows from the region's lower-left corner every
//   `step`, plus the IHP deck's backup column and row ending at the far edge
//   when the region is not covered by whole steps;
// - boundary selection: the rule set's boundary layers in order, then
//   FIXED_BBOX, then the bounding box, with the source stated and the IHP
//   prBoundary/EdgeSeal warning;
// - the arithmetic of global and window rules: merged area over the region
//   (overlaps counted once), the unmerged sum reported when it differs and
//   TAPEOUT-DENSITY-006 when it would change the verdict (Q-TAPEOUT-10,
//   Q-TAPEOUT-76); windows measured on a prefix-sum grid of the window
//   edges, so overlapping windows read each shape once.
// The pure parts are here; check() (fill/api.hpp) runs them over a layout.
//
// Owner: RULES (openspec/changes/m13-tapeout-fill design D3).

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/db/cell.hpp"
#include "hefesto/db/geometry.hpp"
#include "hefesto/db/plane.hpp"
#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/mask/style/style.hpp"
#include "hefesto/tapeout/fill/recipe/recipe.hpp"

namespace hefesto::tapeout::fill {

// ---- layer expressions ----------------------------------------------------

/// One inclusive datatype range; `high` < 0 means "and every larger one" (`a-*`).
struct DatatypeRange {
  int low = 0;
  int high = 0;
  [[nodiscard]] bool contains(int datatype) const noexcept {
    return datatype >= low && (high < 0 || datatype <= high);
  }
  friend bool operator==(const DatatypeRange&, const DatatypeRange&) = default;
};

/// One term of a layer expression.
struct LayerTerm {
  bool subtract = false;              // after `-`
  std::string name;                   // a style layer name; empty for a GDS term
  int layer = -1;                     // GDS layer of a GDS term
  std::vector<DatatypeRange> datatypes;

  [[nodiscard]] bool is_gds() const noexcept { return name.empty(); }
  /// True when the GDS pair is selected by this GDS term.
  [[nodiscard]] bool matches(int gds_layer, int datatype) const noexcept;
  friend bool operator==(const LayerTerm&, const LayerTerm&) = default;
};

/// Parses `expr` ("8/0 + 8/22 - 8/24", "m1_all", "67/0-4,6-9,45-*").
/// TAPEOUT-DENSITY-002 naming the offset of the first problem.
[[nodiscard]] diag::Outcome<std::vector<LayerTerm>> parse_layer_expression(std::string_view expr);

/// The layers of `style` each term selects (indices in style order): a name
/// term every layer of that name, a GDS term every non-temporary layer whose
/// calma pair it matches. A term may select nothing (the layer is absent
/// from this PDK variant; it measures zero).
[[nodiscard]] std::vector<std::vector<std::size_t>> resolve_terms(const std::vector<LayerTerm>& terms,
                                                                  const mask::OutputStyle& style);

// ---- windows --------------------------------------------------------------

/// Which far edges get a backup window when whole steps stop short of them.
struct BackupEdges {
  bool right = true;
  bool top = true;
};

/// The window origins along one axis over [lo, hi): lo, lo + step, ... while
/// the window fits, then, with `backup`, hi - size when the last window ends
/// before hi. A region narrower than `size` has the one origin lo. Empty
/// when hi <= lo or size/step <= 0.
[[nodiscard]] std::vector<db::Coord> axis_origins(db::Coord lo, db::Coord hi, db::Coord size, db::Coord step,
                                                  bool backup);

/// Window origins over `region`, row-major: y outer, x inner, both ascending
/// (the report order).
[[nodiscard]] std::vector<db::Point> window_origins(const db::Rect& region, db::Coord size, db::Coord step,
                                                    BackupEdges backup = {});

/// The grid lines of windows of `size` at `origins`, clipped at `hi`: each
/// window's low and high edge.
[[nodiscard]] std::vector<db::Coord> window_edges(const std::vector<db::Coord>& origins, db::Coord size,
                                                  db::Coord hi);

/// Q-TAPEOUT-248: the IHP density deck reports nothing for a base grid of a
/// single window (its 1 x 1 pass), only for the backup windows beside it, so
/// an IHP rule set leaves that lower-left window out when the region has a
/// backup window. A region of one window only is still measured.
[[nodiscard]] bool deck_skips_first_window(const RuleSet& rules, const db::Rect& region, db::Coord size,
                                           db::Coord step);

/// Areas over a grid of cells, summed in prefix sums, so the area under any
/// rectangle whose edges are grid lines costs O(1). Rectangle areas are kept
/// doubled in 64-bit integers (exact); the triangles of split tiles are
/// clipped exactly to each cell they overlap and kept apart in doubles
/// (their clipped areas are rational).
class AreaGrid {
 public:
  /// Grid lines (sorted and deduplicated here).
  AreaGrid(std::vector<db::Coord> xs, std::vector<db::Coord> ys);

  /// Adds `rect`. Call before finish().
  void add(const db::Rect& rect);
  /// Adds the triangle of the split tile `tile` on the `right_side` of its
  /// `diagonal` (db::TileView's convention), each cell getting exactly the
  /// part of the triangle inside it. Call before finish().
  void add_triangle(const db::Rect& tile, db::Diagonal diagonal, bool right_side);
  /// Adds a solid tile of a plane: its rectangle or its triangle.
  void add(const db::TileView& tile);
  /// Builds the prefix sums; add() must not follow.
  void finish();
  /// The area (not doubled) under `area`, whose edges must be grid lines;
  /// 0 when they are not.
  [[nodiscard]] double area(const db::Rect& area) const;

 private:
  /// The cells [x0, x1) x [y0, y1) that `r` (clipped to the grid) overlaps.
  struct Span {
    db::Rect clipped;
    std::size_t x0, x1, y0, y1;
  };
  [[nodiscard]] std::optional<Span> span_of(const db::Rect& rect) const;
  [[nodiscard]] std::size_t cell(std::size_t ix, std::size_t iy) const noexcept { return iy * nx_ + ix; }
  void add_row(const db::Rect& r, std::size_t iy, std::size_t ix0, std::size_t ix1);

  std::vector<db::Coord> xs_;
  std::vector<db::Coord> ys_;
  std::size_t nx_ = 0;  // cells per row (xs_.size() - 1)
  std::size_t ny_ = 0;
  std::vector<std::int64_t> sums_;    // (nx_+1) x (ny_+1) after finish(); per cell before
  std::vector<double> triangles_;     // the same for the split tiles' triangles (not doubled)
  bool finished_ = false;
};

// ---- boundary -------------------------------------------------------------

/// The region density is measured over and where it came from.
struct Boundary {
  db::Rect box{0, 0, 0, 0};          // internal units
  std::string source;                // the boundary layer's name, "FIXED_BBOX" or "bbox"
  std::vector<diag::Diagnostic> notes;  // TAPEOUT-DENSITY-003 (fallback), -004 (IHP layers differ)
};

/// The bounding box of the shapes the layout writes on one boundary layer,
/// in internal units; nullopt when it has none.
using BoundaryBoxes = std::function<std::optional<db::Rect>(const BoundaryLayer&)>;

/// "Density boundary selection": the first of `rules.boundary` with shapes,
/// else the top cell's FIXED_BBOX, else its bounding box. For an IHP rule
/// set (a `ihp-` PDK) whose first two boundary layers both have shapes with
/// different areas, the first is used with TAPEOUT-DENSITY-004.
[[nodiscard]] Boundary select_boundary(const db::CellDef& top, const RuleSet& rules, const BoundaryBoxes& boxes);

/// The top cell's four-value FIXED_BBOX property, if any.
[[nodiscard]] std::optional<db::Rect> fixed_bbox(const db::CellDef& top);

// ---- arithmetic -----------------------------------------------------------

/// Inclusive bounds: a value fails only when strictly outside. A rule with
/// `exclusive` also fails at the bound itself (Q-TAPEOUT-341).
[[nodiscard]] bool within_bounds(const DensityRule& rule, double value) noexcept;

/// A global rule's value and verdict.
struct GlobalValue {
  double value = 0.0;                 // merged area / region area
  std::optional<double> unmerged;     // the unmerged sum's value, when it differs
  bool pass = true;
  bool unmerged_changes_verdict = false;  // TAPEOUT-DENSITY-006
};

/// `merged` and `unmerged` areas over `region_area` (same units). A region
/// of zero area gives 0.
[[nodiscard]] GlobalValue global_value(const DensityRule& rule, double merged, double unmerged,
                                       double region_area) noexcept;

}  // namespace hefesto::tapeout::fill
