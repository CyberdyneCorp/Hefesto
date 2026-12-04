// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Block update (capability digital-flow-block-import "Block update"; design
// D6; Q-DIGITAL-15). plan_update re-plans the import from the block's
// recorded source, diffs the views by SHA-256 and the LEF pin lists (added,
// removed, renamed by position, moved), and writes nothing; commit_update
// replaces the views through the temporary-folder protocol, rebuilds the
// active representation, keeps every instance's transform and name, and
// marks the instances whose connections may have changed in their parent's
// HEFESTO_BLOCK_STALE, all as one undo group. A failed stopping check leaves
// the block unchanged (DIGITAL-BLOCK-014).
//
// Owner: IMPORT.

#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/digital/block/import/import.hpp"
#include "hefesto/digital/block/pins/pins.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::digital {

struct PinDiff {
  std::vector<std::string> added;
  std::vector<std::string> removed;
  std::vector<std::pair<std::string, std::string>> renamed;  // old, new (same position)
  std::vector<std::string> moved;                            // changed port geometry

  [[nodiscard]] bool changes_connections() const noexcept {
    return !added.empty() || !removed.empty() || !renamed.empty() || !moved.empty();
  }
};

struct UpdatePlan {
  std::string name;
  ImportPlan import;
  std::vector<std::string> views_added;
  std::vector<std::string> views_removed;
  std::vector<std::string> views_changed;
  PinDiff pins;
};

/// The pin diff between two LEF macros (positions in LEF PIN order).
[[nodiscard]] PinDiff diff_pins(const LefMacro& before, const LefMacro& after);

/// Plans an update from the recorded source; a block imported from loose
/// files cannot be updated (DIGITAL-BLOCK-014, proposed Q-DIGITAL-55).
[[nodiscard]] diag::Outcome<UpdatePlan> plan_update(editor::EditorState& editor, std::string_view block);
/// Commits a plan. The result lists the warnings to show: the rebuilt
/// block's load notes and any HEFESTO_BLOCK_STALE value that was malformed
/// (DIGITAL-BLOCK-002) or over its limit (DIGITAL-BLOCK-018) and ignored
/// (Q-DIGITAL-46). A rebuild that fails puts the old block back and fails
/// with DIGITAL-BLOCK-014.
[[nodiscard]] diag::Outcome<std::vector<diag::Diagnostic>> commit_update(editor::EditorState& editor,
                                                                         const UpdatePlan& plan);

}  // namespace hefesto::digital
