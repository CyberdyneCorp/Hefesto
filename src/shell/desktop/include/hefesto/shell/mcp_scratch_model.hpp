// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The scratch review (board docs/design/mockups/AgentMCP.dc.html pin 10;
// capability agent-mcp-server "Scratch-session isolation"; Q-AGENT-20;
// design D15, D19): the cells an agent changed in its desktop scratch
// session, each with its bounding box in µm; the selected cell side by side
// (your layout on the left, the scratch copy on the right); Apply to my
// layout (the checked cells, or all) as one undo step; Discard. Until
// `hefesto-collaboration-and-diff` lands there is no structural diff: the
// review lists cells and opens each beside the original.
//
// Toolkit-free and unit-tested (tests/unit/mcp/shell/). Owner: SHELL.

#pragma once

#include <cstddef>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/shell/mcp_ports.hpp"

namespace hefesto::shell::mcp {

struct ScratchRow {
  std::string name;
  std::string change;  // "modified" or "new"
  std::string bbox;    // "0.000 0.000 1.380 2.720 µm"
  bool checked = true;
  bool selected = false;

  friend bool operator==(const ScratchRow&, const ScratchRow&) = default;
};

/// The side-by-side panes of the selected cell.
struct ScratchSideBySide {
  std::string left_title;   // "Your layout · inv_1" ("not in your layout" for a new cell)
  std::string right_title;  // "Scratch · inv_1"
  std::optional<db::Rect> left_bbox;
  db::Rect right_bbox;
};

struct ScratchReviewView {
  std::string title;  // "Scratch session · claude-code"
  std::vector<ScratchRow> rows;
  std::optional<ScratchSideBySide> side_by_side;
  std::string apply_label;  // "Apply 2 cells to my layout"
  bool can_apply = false;
  bool can_discard = false;
  std::string message;      // the last Apply / Discard result or error
  std::string empty_text;   // shown when there is nothing to review
};

/// "0.000 0.000 1.380 2.720 µm" with `microns_per_unit` (the technology's scale).
[[nodiscard]] std::string bbox_text(const db::Rect& r, double microns_per_unit);

class McpScratchModel {
 public:
  /// `port` may be null (no scratch session).
  McpScratchModel(McpScratchPort* port, double microns_per_unit);

  /// Re-reads the changed cells (keeps the selection and unchecked cells by name).
  void refresh();
  void select(std::size_t row);
  void set_checked(std::size_t row, bool checked);

  [[nodiscard]] ScratchReviewView view() const;

  /// Applies the checked cells (all when every row is checked) as one undo step.
  diag::Status apply();
  void discard();

 private:
  [[nodiscard]] std::vector<std::string> checked_cells() const;
  void fill_rows(ScratchReviewView& v) const;

  McpScratchPort* port_;
  double microns_per_unit_;
  std::vector<ScratchCell> cells_;
  std::set<std::string> unchecked_;
  std::optional<std::string> selected_;
  std::string message_;
  bool discarded_ = false;
};

}  // namespace hefesto::shell::mcp
