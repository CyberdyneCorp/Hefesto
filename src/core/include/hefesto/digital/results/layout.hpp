// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Opening a run's final layout (capability digital-flow-results "Opening
// the final layout"; design D10). The GDS is chosen from final/gds/: the
// only file, else the one whose name starts with the design name (the
// exact `<design>.gds` first, then byte order). It is read with read-only
// vendor views (gds-read) into the session's technology and every cell it
// defined is marked no_edit, so it is closed without saving. final/def/ and
// final/mag/ are the alternatives offered; importing the run's final views
// as a block is digital-flow-block-import's (block import run).
//
// Owner: RESULTS.

#pragma once

#include <optional>
#include <string>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/digital/results/summary.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::digital::results {

struct FinalLayoutChoice {
  std::optional<platform::Path> gds;      // the file "open final layout" reads
  std::optional<platform::Path> def;      // final/def/<design>.def (or the only one)
  std::optional<platform::Path> mag_dir;  // final/mag/ when it holds .mag files
  bool can_import_block = false;          // final/ holds a LEF view (block import run)
};

/// The choice rule over `run`'s final/ folder (reads directory listings only).
[[nodiscard]] FinalLayoutChoice choose_final_layout(platform::FileSystem& files, const RunResults& run);

/// The layout comparison of two runs ("Comparing runs"; Q-DIGITAL-29,
/// m10-diff-collab task 9.1): the `diff` of their final layouts, the
/// baseline first.
struct LayoutComparison {
  /// "diff -scope hier <baseline>.mag <other>.mag" for the Tcl console, so a
  /// path with blanks is in braces; empty when unavailable.
  std::string command;
  std::string notice;  // why it is unavailable
};

/// Both runs need their design's cell in final/mag/, which is what `diff`
/// reads; a run without one (LibreLane writes it with Magic's stream-out
/// step) makes the comparison unavailable. Reads directory listings only.
[[nodiscard]] LayoutComparison plan_layout_comparison(platform::FileSystem& files, const RunResults& baseline,
                                                      const RunResults& other);

/// Reads the chosen GDS read-only and returns the top cell name (the design
/// name when the file defines it). DIGITAL-RESULT-001 when there is no GDS
/// or the read fails.
[[nodiscard]] diag::Outcome<std::string> open_final_layout(editor::EditorState& editor, platform::FileSystem& files,
                                                           const RunResults& run);

}  // namespace hefesto::digital::results
