// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// What a stored run is compared with to tell whether it is stale
// (capability reliability-ir-drop, "Reliability run storage"; Q-RELIABILITY-43):
// a copy of the design state of a session, which a worker thread can use
// while the session goes on.
//
// Owner: IR (shared with SIGNOFF).

#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/reliability/store/store.hpp"

namespace hefesto::db {
class CellDef;
}
namespace hefesto::editor {
struct EditorState;
}
namespace hefesto::tech {
class Technology;
}

namespace hefesto::reliability {

/// A cell of the session: its children, the file it is saved in (empty:
/// none found) and whether it has unsaved edits.
struct DesignCell {
  std::vector<std::string> children;
  platform::Path saved;
  bool modified = false;
};

/// Immutable once made: it refers to nothing of the session but the
/// (immutable) technology.
struct DesignSnapshot {
  std::shared_ptr<const tech::Technology> technology;  // nullptr: none loaded
  std::string extract_style;
  std::map<std::string, DesignCell> cells;
  /// Why there is no layout to compare runs with; every run is then stale.
  std::string unavailable;
};

/// The state of the hierarchy of `top`, or of every cell of the session
/// when it is nullptr. Looks the cells' files up as `load` does, reads none.
[[nodiscard]] DesignSnapshot snapshot_design(const editor::EditorState& editor, platform::FileSystem& files,
                                             const db::CellDef* top = nullptr);

/// Why the stored run is stale against `design` now, as a clause without a
/// full stop (`core has unsaved edits`); empty when it is not. Reads the
/// saved files of the run's hierarchy, its jobs, the setup file and, for an
/// EM run, the effective rules, in `project`.
[[nodiscard]] std::string stale_reason(const StoredRun& run, const DesignSnapshot& design, platform::FileSystem& files,
                                       const platform::Path& project);

}  // namespace hefesto::reliability
