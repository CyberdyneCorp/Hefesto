// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The sky130 stepped density check (capability tapeout-fill-and-density,
// requirement "sky130 stepped density check"; openspec/changes/m13-tapeout-fill
// design D9, D13), the flow of open_pdks check_density.py @ c6df28c1:
// - the extent (FIXED_BBOX, else the top cell's bounding box) cut into 70 µm
//   tiles, row-major (y outer, x inner); the last column and row weighted by
//   xfrac and yfrac;
// - each tile flattened without labels into a scratch cell and measured over
//   that cell's bounding box, the reference denominator (Q-TAPEOUT-5);
// - every 700 µm window (10 x 10 tiles, step one tile) and the whole chip
//   weighted as the script weighs them, in the script's floating-point order;
// - the script's limits and error lines; POLY measured but never bounded
//   (Q-TAPEOUT-16); the limits come from the rule set in use (the bundled
//   `sky130-checkdensity`, or the project's or PDK pack's definition of it,
//   Q-TAPEOUT-45), the script's own when no rule set is given;
// - alongside each reference value the true-window density (the covered
//   area over the window's area inside the extent), flagged where the two
//   differ by 0.001 or more; the verdict uses the reference values
//   (Q-TAPEOUT-5).
// The result is data for the report writers (REPORT) and the rule-set check
// (RULES); this module writes no file.
//
// Owner: COVERAGE (openspec/changes/m13-tapeout-fill design D3).

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/db/cell.hpp"
#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/fill/api.hpp"
#include "hefesto/tapeout/fill/recipe/recipe.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::tapeout::fill {

/// Tiles per window side (700 µm / 70 µm).
inline constexpr std::int64_t kSteppedWindowTiles = 10;
/// Where the reference and true-window values are flagged as different.
inline constexpr double kTrueWindowTolerance = 0.001;
/// The layers of the check, in the script's order.
inline constexpr std::size_t kSteppedLayerCount = 8;

/// One layer of the check as check_density.py names, measures and bounds it.
struct SteppedLayer {
  /// The name the script prints (`FOM`, `POLY`, `LI`, `MET1`…`MET5`).
  std::string_view name;
  /// The `density` output-style layer measured (`fom_all`, …).
  std::string_view cif_layer;
  /// Bounds: fails when the value is < min, else when > max (strict). The
  /// error lines print them as percentages (`< 33%`).
  std::optional<double> min;
  std::optional<double> max;

  /// POLY: measured and printed, never bounded (Q-TAPEOUT-16).
  [[nodiscard]] bool informational() const noexcept { return !min && !max; }
};

/// FOM, POLY, LI, MET1..MET5 with the limits of check_density.py.
[[nodiscard]] const std::array<SteppedLayer, kSteppedLayerCount>& stepped_layers() noexcept;

/// The bounds the check applies: per layer (stepped_layers() order), one set
/// for the windows and one for the whole chip, and the file they came from.
struct SteppedBounds {
  std::array<SteppedLayer, kSteppedLayerCount> window;
  std::array<SteppedLayer, kSteppedLayerCount> global;
  /// The rule set's id and origin (the file it was read from); empty for the
  /// script's own limits.
  std::string rule_set;
  std::string origin;
};

/// The script's own limits, for windows and the whole chip alike.
[[nodiscard]] const SteppedBounds& bundled_stepped_bounds();

/// The bounds of `rules`: each layer takes the first window-scope and the
/// first global-scope rule whose `layer` is its density layer (`m1_all`, ...).
/// A layer the set has no blocking rule for is measured but not bounded, as
/// POLY is (the rule set in use is the whole definition, Q-TAPEOUT-45).
[[nodiscard]] SteppedBounds stepped_bounds(const RuleSet& rules);

/// The outcome of one value against its layer's bounds.
enum class BoundCheck : std::uint8_t { pass, below, above, unbounded };

/// The bound check of check_density.py (`< min`, else `> max`).
[[nodiscard]] BoundCheck check_bounds(const SteppedLayer& layer, double value) noexcept;
[[nodiscard]] constexpr bool passes(BoundCheck c) noexcept { return c == BoundCheck::pass || c == BoundCheck::unbounded; }

/// `***Error:  <name> Density < NN%` (below) or `> NN%` (above); empty
/// otherwise.
[[nodiscard]] std::string stepped_error_line(const SteppedLayer& layer, BoundCheck check);

/// The tile grid over the extent (steps 2-3 of the requirement).
struct SteppedShape {
  db::Rect extent{0, 0, 0, 0};
  std::int64_t step_x = 0;  // internal units (70 µm)
  std::int64_t step_y = 0;
  std::int64_t xtiles = 0;  // ceil(W / T)
  std::int64_t ytiles = 0;
  double xfrac = 1.0;       // 1 - (xtiles*T - W) / T; exactly 0.0 becomes 1.0
  double yfrac = 1.0;

  [[nodiscard]] std::int64_t tile_count() const noexcept { return xtiles * ytiles; }
  /// (xtiles - 9) * (ytiles - 9): the script's `total tiles`.
  [[nodiscard]] std::int64_t window_count() const noexcept {
    return (xtiles - (kSteppedWindowTiles - 1)) * (ytiles - (kSteppedWindowTiles - 1));
  }
  /// The box of tile (x, y), not clipped (the script's flatten box).
  [[nodiscard]] db::Rect tile_box(std::int64_t x, std::int64_t y) const noexcept;
  /// The tiles of window (x, y) clipped to the extent.
  [[nodiscard]] db::Rect window_area(std::int64_t x, std::int64_t y) const noexcept;
};

/// The grid of `extent` with steps `step_x` x `step_y` (both > 0), the
/// script's Tcl arithmetic: ceil of a double division, the fractions in
/// double precision.
[[nodiscard]] SteppedShape stepped_shape(const db::Rect& extent, std::int64_t step_x, std::int64_t step_y);

/// One measured tile.
struct SteppedTile {
  /// Magic's single-precision coverage over the tile cell's bounding box,
  /// widened to double as the script reads it.
  std::array<double, kSteppedLayerCount> reference{};
  /// The covered area per layer inside the extent (CIF units squared): the
  /// true numerator (Q-TAPEOUT-75 (b)); paint past FIXED_BBOX is not counted.
  std::array<std::int64_t, kSteppedLayerCount> covered{};
  /// The tile box clipped to the extent (CIF units squared): the true
  /// denominator.
  std::int64_t area = 0;
};

/// One 700 µm window of one layer.
struct SteppedWindow {
  std::int64_t x = 0;  // the script's `Tile (x, y)`
  std::int64_t y = 0;
  db::Rect area{0, 0, 0, 0};  // its tiles' boxes clipped to the extent (internal units)
  double reference = 0.0;     // the script's value (decides `check`)
  double true_value = 0.0;    // covered area / window area inside the extent
  bool differs = false;       // |reference - true_value| >= 0.001
  BoundCheck check = BoundCheck::pass;
};

/// The whole-chip value of one layer.
struct SteppedGlobal {
  double reference = 0.0;
  double true_value = 0.0;
  bool differs = false;
  BoundCheck check = BoundCheck::pass;
};

/// The windows of one layer, y then x ascending (the script's order), kept
/// as compact columns (17 bytes per window): a window's position and area
/// follow from the grid, so operator[] rebuilds the SteppedWindow.
class SteppedWindows {
 public:
  SteppedWindows() = default;
  explicit SteppedWindows(const SteppedShape& shape);

  [[nodiscard]] std::size_t size() const noexcept { return reference_.size(); }
  [[nodiscard]] bool empty() const noexcept { return reference_.empty(); }
  [[nodiscard]] SteppedWindow operator[](std::size_t i) const;

  void reserve(std::size_t n);
  /// Appends the next window in the script's order.
  void push_back(double reference, double true_value, bool differs, BoundCheck check);

 private:
  std::int64_t columns_ = 0;  // windows per row
  SteppedShape shape_;
  std::vector<double> reference_;
  std::vector<double> true_value_;
  std::vector<std::uint8_t> flags_;  // BoundCheck in bits 0-1, differs in bit 2
};

struct SteppedLayerResult {
  SteppedWindows windows;
  SteppedGlobal global;
  bool pass = true;  // every window and the global value pass (always for POLY)
};

struct SteppedResult {
  SteppedShape shape;
  bool fixed_bbox = false;  // the extent came from FIXED_BBOX
  std::array<SteppedLayerResult, kSteppedLayerCount> layers;  // stepped_layers() order
  SteppedBounds bounds;     // the bounds checked (error lines, the rule set's source)
  bool pass = true;         // the verdict, on the reference values
  /// The measured tiles, row-major (stepped_check() keeps them for the
  /// reference text's per-tile lines; aggregate_stepped() leaves it empty).
  std::vector<SteppedTile> tiles;
  /// The grid has fewer than 10 tiles in x or y (but at least one in each).
  /// With magic-compat ON stepped_check() still measures and keeps the
  /// tiles, as check_density.py prints every tile before its too-small line
  /// (Q-TAPEOUT-247); nothing is aggregated and `pass` is false.
  bool too_small = false;
};

/// TAPEOUT-DENSITY-001 with the script's text.
[[nodiscard]] diag::Diagnostic too_small_error();

/// TAPEOUT-DENSITY-001 with the script's text when the grid has fewer than
/// 10 tiles in x or y; TAPEOUT-DENSITY-007 when it has more tiles than
/// `max_tiles` (Limits::max_windows_per_rule, Q-TAPEOUT-46). Nothing else is
/// checked.
[[nodiscard]] diag::Status check_stepped_shape(const SteppedShape& shape,
                                               std::uint64_t max_tiles = Limits{}.max_windows_per_rule);
/// The tile-count part of check_stepped_shape() alone (TAPEOUT-DENSITY-007).
[[nodiscard]] diag::Status check_stepped_tiles(const SteppedShape& shape,
                                               std::uint64_t max_tiles = Limits{}.max_windows_per_rule);

/// The progress total of a run on `shape`: one step per tile, then one per
/// window row of each layer.
[[nodiscard]] std::uint64_t stepped_progress_total(const SteppedShape& shape) noexcept;

/// Steps 6-7 and the limits (`bounds`) on measured tiles (`tiles` row-major, one per
/// tile of `shape`; shape checked by check_stepped_shape). The reference
/// values are summed exactly as CPython >= 3.12 does (builtin sum() of
/// floats is Neumaier-compensated), so they match the script bit for bit.
/// `controls.cancel` is checked before every window row of every layer
/// (set = TAPEOUT-DENSITY-009); `controls.progress` is called after every
/// row, counting on from `done` towards stepped_progress_total().
[[nodiscard]] diag::Outcome<SteppedResult> aggregate_stepped(const SteppedShape& shape,
                                                             std::span<const SteppedTile> tiles,
                                                             const RunControls& controls, std::uint64_t done,
                                                             const SteppedBounds& bounds = bundled_stepped_bounds());
/// The same, never cancelled and without progress.
[[nodiscard]] SteppedResult aggregate_stepped(const SteppedShape& shape, std::span<const SteppedTile> tiles,
                                              const SteppedBounds& bounds = bundled_stepped_bounds());

/// CPython's builtin sum() over floats (Neumaier compensation, start 0).
[[nodiscard]] double python_sum(std::span<const double> values) noexcept;

struct SteppedRequest {
  const editor::EditorState* session = nullptr;  // read only (caller holds the read lock)
  const db::CellDef* top = nullptr;
  /// The output style measured (`cif ostyle density`).
  std::string_view style = "density";
  /// The tile size in internal units; 0 = 70 µm in the session's units
  /// (`box size 70um 70um`).
  std::int64_t step = 0;
  /// The Q-MASK-325 split-tile rule and the flatten's compat behaviour.
  bool magic_compat = true;
  /// The rule set whose bounds apply (stepped_bounds()); nullptr = the
  /// script's own limits. Not owned; read during the call only.
  const RuleSet* rules = nullptr;
  /// cancel (checked before every tile and every window row; set = stop
  /// with TAPEOUT-DENSITY-009), progress (after every tile and window row,
  /// (steps done, stepped_progress_total()), from any worker thread but
  /// never concurrently), threads (0 = hardware concurrency; the result does
  /// not depend on it) and limits.max_windows_per_rule (TAPEOUT-DENSITY-007).
  /// The other fields are not used here.
  RunControls controls;
};

/// The whole check on `request.top`. Errors: TAPEOUT-DENSITY-001 (too
/// small; with magic-compat ON and at least one tile each way, the result
/// instead holds the measured tiles with `too_small` set), TAPEOUT-DENSITY-007 (too many tiles), the style errors of
/// density_style(), MASK-GEN-001 when the style lacks a measured layer,
/// TAPEOUT-DENSITY-009 when cancelled. Nothing is produced on error.
[[nodiscard]] diag::Outcome<SteppedResult> stepped_check(const SteppedRequest& request);

}  // namespace hefesto::tapeout::fill
