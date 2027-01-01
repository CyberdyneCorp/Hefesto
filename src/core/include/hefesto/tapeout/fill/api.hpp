// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The interface of fill generation and density checks (capability
// tapeout-fill-and-density; openspec/changes/m13-tapeout-fill/design.md D4).
// status() and check() are what tapeout-signoff-checklist calls for its fill
// and density items; Recipe::options.gds_layers and FillRequest::reserved
// are what tapeout-shuttle-packages sets. These signatures stay stable from
// round 2 on; a change is stated in the round PR.
//
// Definitions: generate() dispatches in fill/api.cpp (SCAFFOLD); apply() and
// status() are FILLCELL's (fill/cell/), check() is RULES' (fill/density/
// check.cpp), and write_reports() is REPORT's (fill/report/).
// Round 2 added fields to RuleResult and DensityReport, round 3 to
// FillRequest (host, layout; round 4: rules), FillCellPlan (painted shapes' types, the tile
// abstracts of sky130) and FillResult (notes, output); all additive, the
// four function signatures are unchanged.
//
// Owner: SCAFFOLD (declarations).

#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/fill/recipe/limits.hpp"
#include "hefesto/tapeout/fill/recipe/recipe.hpp"

namespace hefesto::db {
class CellDef;
}

namespace hefesto::cmd {
class CommandRegistry;
}

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::platform {
class FileSystem;
struct PlatformServices;
}

namespace hefesto::tapeout::fill {

/// What every long fill or density run takes (design D13).
struct RunControls {
  const std::atomic<bool>* cancel = nullptr;          // checked per tile and per window; nullptr = not cancellable
  std::function<void(std::uint64_t done, std::uint64_t total)> progress;  // per tile or window; empty = none
  unsigned threads = 0;                                // 0 = hardware concurrency
  Limits limits;
  bool keep_tiles = false;                             // -keep (Q-TAPEOUT-47)
  std::optional<std::filesystem::path> output_dir;     // -o; empty = the rule of the flow
};

/// One placed fill rectangle of the plan, in the top cell's coordinates.
struct FillShape {
  std::string layer;   // the recipe's fill layer name
  db::Rect rect;
  std::string type;    // the layout type apply() paints (the recipe's paint_type)
  friend bool operator==(const FillShape&, const FillShape&) = default;
};

/// One sky130 tile as apply() instances it: a read-only abstract whose
/// geometry is the tile's structure in the written `.gds.gz`
/// (FillCellPlan::gds_file), as the reference's final session holds it.
struct PlannedTile {
  std::string name;              // <top>_fill_pattern_<x>_<y>
  db::Rect comment;              // the COMMENT box (after the clamp)
  db::Rect fixed_bbox;           // FIXED_BBOX (unclipped)
  std::uint64_t gds_start = 0;   // after the structure's STRNAME, in the uncompressed stream
  std::uint64_t gds_end = 0;     // after its ENDSTR
  friend bool operator==(const PlannedTile&, const PlannedTile&) = default;
};

/// What apply() writes: the fill cell and, for sky130, its tiles.
struct FillCellPlan {
  std::string cell_name;                 // <top>_fill_pattern (sky130) or <top>_fill
  std::vector<FillShape> shapes;         // native and paint flows
  std::vector<std::string> tile_cells;   // sky130: <top>_fill_pattern_<x>_<y>, tile index order
  std::string recipe_id;
  std::vector<PlannedTile> tiles;        // sky130: one per tile_cells entry, same order
  std::string gds_file;                  // sky130: the written <top>_fill_pattern.gds.gz
};

/// A window that stays below its minimum after fill (TAPEOUT-FILLGEN-007).
struct WindowShortfall {
  std::string layer;
  db::Rect window;
  double value = 0.0;
  double minimum = 0.0;
};

struct FillStats {
  std::uint64_t tiles = 0;
  std::uint64_t windows = 0;
  std::uint64_t shapes = 0;
};

/// What the sky130 flow needs to run the reference's steps in a private
/// session of its own (design D6): the command registry and the platform
/// services (files, PDK store, clock, ...). The paint and native flows do
/// not use it.
struct FillHost {
  const cmd::CommandRegistry* registry = nullptr;
  const platform::PlatformServices* services = nullptr;
  bool magic_compat = true;
};

struct FillRequest {
  const editor::EditorState* session = nullptr;  // read only
  const db::CellDef* top = nullptr;
  const Recipe* recipe = nullptr;
  std::vector<db::Rect> reserved;                // shuttle-reserved regions (caller-provided)
  RunControls controls;
  FillHost host;                                 // sky130 flow (round 3)
  /// The layout file the sky130 flow reads, as generate_fill.py and
  /// generate_fill_mag.py do (`fillgen run <layout>`, Q-TAPEOUT-310); empty:
  /// the session's `top`, written to the flow's cache as GDS and read as
  /// generate_fill.py reads it (Q-TAPEOUT-346).
  std::optional<std::filesystem::path> layout;
  /// The layout file the user named when the fill is generated from the
  /// session instead (unsaved edits, Q-TAPEOUT-317): the output still goes
  /// where the reference writes it for that file (Q-TAPEOUT-310), and a
  /// `.mag` file's cell is still filled as generate_fill_mag.py fills it.
  std::optional<std::filesystem::path> named_layout;
  /// The recipe's rule set (native flow): its boundary layers give the
  /// region filled and its window minimums decide what is a shortfall;
  /// nullptr: FIXED_BBOX or the bounding box, and the layers' targets.
  const RuleSet* rules = nullptr;
};

struct FillResult {
  FillCellPlan plan;
  std::vector<WindowShortfall> shortfalls;
  FillStats stats;
  std::vector<diag::Diagnostic> notes;           // warnings of the run (-004, -005, -010), in order
  std::optional<std::filesystem::path> output;   // sky130: the written <top>_fill_pattern.gds.gz
};

/// Generates fill for `request.recipe`, dispatching on its kind.
[[nodiscard]] diag::Outcome<FillResult> generate(const FillRequest& request);

/// Replaces the fill cell of `top` with `result` in one undo group and
/// stores the digest property (FILLCELL).
[[nodiscard]] diag::Status apply(editor::EditorState& session, db::CellDef& top, FillResult&& result);

enum class FillStatus : std::uint8_t { none, current, stale };

/// Fill status of `top` ("Fill staleness"; Q-TAPEOUT-48).
[[nodiscard]] FillStatus status(const editor::EditorState& session, const db::CellDef& top);

struct DensityRequest {
  const editor::EditorState* session = nullptr;
  const db::CellDef* top = nullptr;
  const RuleSet* rules = nullptr;
  RunControls controls;
};

/// One measured window of a rule ("Density report").
struct DensityWindow {
  db::Rect window;
  double value = 0.0;                    // the verdict value (the reference value for sky130)
  std::optional<double> reference;       // sky130: the reference denominator's value (Q-TAPEOUT-5)
  std::optional<double> true_window;     // sky130: the true-window value (Q-TAPEOUT-5)
  bool differs = false;                  // |reference - true_window| >= 0.001
  bool pass = true;
};

/// One rule's result.
struct RuleResult {
  std::string rule_id;
  std::string layer;
  RuleScope scope = RuleScope::global;
  std::optional<double> min;
  std::optional<double> max;
  std::vector<DensityWindow> windows;    // row-major, y then x ascending
  std::optional<double> global_value;    // merged area (global scope)
  std::optional<double> global_true_window;  // sky130: the whole chip's true value (Q-TAPEOUT-5)
  std::optional<double> unmerged_value;  // reported when it differs from the merged value (Q-TAPEOUT-10)
  bool native_not_signoff = false;       // KLayout-defined rule (Q-TAPEOUT-51)
  bool checked = true;                   // false: a region rule, not measured natively (Q-TAPEOUT-235)
  bool exclusive = false;                // a value equal to a bound fails (Q-TAPEOUT-341)
  bool blocking = true;                  // a failing non-blocking rule does not fail the report
  bool pass = true;                      // no verdict when !checked: every report says "not measured"
  std::optional<diag::Diagnostic> stopped;  // e.g. TAPEOUT-DENSITY-007; the other rules still run
};

struct SteppedResult;  // fill/density/stepped.hpp

/// The density report (design D4, D11).
struct DensityReport {
  std::string pdk;
  std::string version;
  std::string rule_set;
  std::string rule_set_origin;           // the file the rule set came from
  std::string boundary_source;           // boundary layer name, "FIXED_BBOX" or "bbox"
  db::Rect boundary;                     // internal units, as every window rect
  std::vector<RuleResult> rules;
  bool pass = true;
  /// Micrometres per internal unit (the JSON and the table print µm).
  double um_per_unit = 0.0;
  /// The layout the run read, as the reference text names it (the file
  /// name; empty: the top cell's name).
  std::string layout_file;
  /// Diagnostics of the run, in order: boundary fallback (-003), IHP
  /// boundary layers (-004), violations (-005), unmerged verdict (-006),
  /// native results (-008), rules stopped at a limit (-007).
  std::vector<diag::Diagnostic> notes;
  /// The sky130 stepped check behind a check-density rule set, for the
  /// reference text (REPORT); nullptr for native rule sets.
  std::shared_ptr<const SteppedResult> stepped;
};

/// Runs every rule of `request.rules` (RULES).
[[nodiscard]] diag::Outcome<DensityReport> check(const DensityRequest& request);

/// Where write_reports() puts the files (Q-TAPEOUT-50).
struct ReportPaths {
  std::filesystem::path directory;       // <project>/tapeout/density/ or -o
  std::string top;                       // <top>.json, <top>.txt, <top>.check_density.log
  platform::FileSystem* fs = nullptr;    // where to write; nullptr = the local file system
};

/// Writes the JSON, the table and, for exact rule sets, the reference text,
/// each atomically (REPORT).
[[nodiscard]] diag::Status write_reports(const DensityReport& report, const ReportPaths& paths);

}  // namespace hefesto::tapeout::fill
