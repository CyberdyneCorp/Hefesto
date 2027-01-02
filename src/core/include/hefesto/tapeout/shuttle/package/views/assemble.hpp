// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Final layout assembly (capability tapeout-shuttle-packages "Final layout
// assembly"; design D7; Q-TAPEOUT-26, -156): user top, then seal ring
// (port), fill (port) and program identification cells.
// - A required step whose port is unavailable passes when the profile's cell
//   pattern matches a cell already in the hierarchy; else assembly stops
//   (TAPEOUT-SHUTTLE-001/-002) unless `draft`, which skips the step with a
//   TAPEOUT-SHUTTLE-314 warning, and a draft package is never ready.
// - With an available fill port only the design's own fill passes the fill
//   step (has_own_fill, Q-TAPEOUT-343): a standard-cell filler does not, and
//   a stale fill cell stops assembly (TAPEOUT-SHUTTLE-332).
// - When a port is available, the assembled top is a scratch cell named
//   after the package top holding one instance of the design cell; the port
//   adds its geometry there, so the user's layout is never changed. The
//   design cell must have another name (TAPEOUT-SHUTTLE-328, Q-TAPEOUT-157).
//   discard_assembly removes the scratch cell after the views are written.
// - Identification cells (wafer.space Chip-on-Board) are checked: each used
//   exactly once in the hierarchy (TAPEOUT-SHUTTLE-313).
//
// Owner: PACKAGE.

#pragma once

#include <string>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/shuttle/ports/shuttle_ports.hpp"
#include "hefesto/tapeout/shuttle/profile/profile.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::db {
class CellDef;
}

namespace hefesto::tapeout::shuttle {

struct AssemblyRequest {
  ProgramProfile profile;
  std::string top;          // the package top name
  std::string design_cell;  // the user's cell; empty = `top`
  std::string slot;         // the chosen slot (or tiles) name
  std::string option;       // the selected identification option (e.g. "cob"), empty for none
  bool draft = false;
  ShuttlePorts ports;
};

struct AssemblyResult {
  std::string assembled_top;       // the cell to write (the design cell, or the scratch cell)
  bool scratch = false;            // assembled_top is a scratch cell made by this assembly
  bool seal_ring_skipped = false;  // draft: the seal-ring step could not run
  bool fill_skipped = false;       // draft: the fill step could not run
  /// The fill of the assembled layout when the profile requires fill:
  /// current when this assembly generated it, else the design cell's status.
  FillFreshness fill = FillFreshness::unknown;
  std::vector<diag::Diagnostic> warnings;
};

[[nodiscard]] diag::Outcome<AssemblyResult> assemble_top(const AssemblyRequest& request, editor::EditorState& editor);

/// Removes the scratch cell of `result` (nothing when there is none).
void discard_assembly(const AssemblyResult& result, editor::EditorState& editor);

/// Whether `design` holds fill of its own: a child named `<design>_fill` or
/// `<design>_fill_pattern`, or a direct child that matches one of `patterns`
/// and is not a leaf cell used more than once (a standard-cell filler).
[[nodiscard]] bool has_own_fill(const db::CellDef& design, const std::vector<std::string>& patterns);

/// True when `name` matches the glob `pattern` (`*` and `?`).
[[nodiscard]] bool glob_match(std::string_view pattern, std::string_view name) noexcept;

}  // namespace hefesto::tapeout::shuttle
