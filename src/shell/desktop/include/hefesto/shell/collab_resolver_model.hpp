// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The conflict resolver and the change-on-disk prompt (board
// docs/design/mockups/CollabConflicts.dc.html; capability
// hefesto-collaboration-and-diff "Document sync" and "Git-friendly
// workflow"; Q-COLLAB-10, -20; openspec/changes/m10-diff-collab design D10,
// D11, tasks 8.4, 11.6, 11.7):
//
//   - ConflictResolverModel: one row per conflict of a merge sidecar, or per
//     difference of a sync conflict; Save writes the cell once every row
//     has a side, then removes the sidecar or marks the conflict resolved;
//   - DiskChangeModel: "<cell> changed on disk" with Reload, Keep mine and
//     Compare, on window focus and when hook C1 refused a save.
//
// Toolkit-free and unit-tested without the desktop build
// (src/shell/desktop/collab_models).
//
// Owner: SHELL (COLLAB).

#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/collab/merge/resolve.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/platform/file_versions.hpp"

namespace hefesto::shell {

struct ResolverRow {
  bool resolved = false;      // ● resolved, ▲ unresolved
  std::string kind;           // "paint", "instance", "region 2", "regions 1, 3"
  std::string where;          // the plane or key
  std::string box;            // "(0,0)–(10,10)"; "—" when there is none
  std::string changes;        // "ndiffusion only in mine, pdiffusion only in theirs"
  collab::Take take = collab::Take::undecided;
  bool can_take_theirs = true;
  std::string why_not;        // why theirs cannot be taken
};

class ConflictResolverModel {
 public:
  /// The merge conflicts of the loaded cell `cell`: its sidecar beside its
  /// file. COLLAB-MERGE-007 when there is none or it cannot be read back.
  [[nodiscard]] static diag::Outcome<ConflictResolverModel> open_merge(editor::EditorState& editor,
                                                                      platform::FileSystem& files,
                                                                      const std::string& cell);
  /// The sync conflict of `cell` with `version` (Q-COLLAB-20: two-way, no
  /// common base). COLLAB-SYNC-002 when the version cannot be read.
  [[nodiscard]] static diag::Outcome<ConflictResolverModel> open_sync(editor::EditorState& editor,
                                                                     platform::FileSystem& files,
                                                                     const std::string& cell,
                                                                     platform::ConflictVersion version);
  /// How many conflicts the banner of a cell just loaded names; nullopt
  /// when its file has no readable sidecar.
  [[nodiscard]] static std::optional<std::size_t> pending_conflicts(editor::EditorState& editor,
                                                                    platform::FileSystem& files,
                                                                    const std::string& cell);

  [[nodiscard]] bool sync() const noexcept { return version_.has_value(); }
  /// "Resolve merge conflicts in inv", "Resolve sync conflict in inv".
  [[nodiscard]] std::string title() const;
  /// The names of the two sides: "ours" and "theirs", or "this device" and
  /// the other device's name.
  [[nodiscard]] std::string mine_name() const;
  [[nodiscard]] std::string theirs_name() const;

  [[nodiscard]] std::vector<ResolverRow> rows() const;
  /// Ignored for a side that cannot be taken.
  void choose(std::size_t row, collab::Take take);
  [[nodiscard]] std::size_t resolved() const noexcept;
  [[nodiscard]] bool can_save() const noexcept { return resolved() == takes_.size(); }
  /// "4 of 6 resolved".
  [[nodiscard]] std::string progress() const;
  /// "Resolve every conflict first (2 left)"; empty when Save is enabled.
  [[nodiscard]] std::string save_tooltip() const;

  /// Keeps a copy of the cell's file (Q-COLLAB-34; the status line says
  /// where), writes the resolved cell to it, removes the sidecar (or marks the
  /// conflict version resolved) and reads the cell again through
  /// `dispatcher`. Nothing is written when a choice is open, the copy cannot
  /// be made (COLLAB-SYNC-003), the cell is read-only, the cell or the
  /// sidecar changed since the resolver opened, or the file changed on disk
  /// (COLLAB-SYNC-001). The status line on success.
  [[nodiscard]] diag::Outcome<std::string> save(cmd::Dispatcher& dispatcher);

 private:
  ConflictResolverModel(editor::EditorState& editor, platform::FileSystem& files, std::string cell);
  [[nodiscard]] diag::Status open_cell();
  [[nodiscard]] diag::Status check_unchanged();
  [[nodiscard]] diag::Status finish();

  editor::EditorState* editor_;
  platform::FileSystem* files_;
  std::string cell_;
  std::string file_;          // the cell's file
  std::string mine_;          // the cell when the resolver opened
  std::string sidecar_text_;  // merge: the sidecar when the resolver opened
  std::optional<platform::ConflictVersion> version_;  // sync
  collab::Resolution resolution_;
  std::vector<collab::Take> takes_;
};

// --- changed on disk --------------------------------------------------------------------

struct DiskChangePrompt {
  std::string cell;
  std::string file;
  bool on_save = false;   // hook C1 refused a save
  bool unsaved = false;   // Reload discards changes: the danger style
  std::string title;      // "inv changed on disk", "inv changed on disk, not saved"
  std::string body;
  std::string reload_accessibility;
  std::string keep_accessibility;
  static constexpr const char* compare_accessibility = "Compare the file on disk with my version";
};

/// One prompt per changed cell; several queue in name order.
class DiskChangeModel {
 public:
  DiskChangeModel(editor::EditorState& editor, platform::FileSystem& files) : editor_(editor), files_(files) {}

  /// The window gained focus: queues every loaded cell whose file changed.
  void on_focus();
  /// A command finished: queues the cell when `result` holds the refusal of
  /// hook C1 (COLLAB-SYNC-001).
  void on_save_result(const std::string& cell, const cmd::CommandResult& result);

  [[nodiscard]] std::optional<DiskChangePrompt> prompt() const;

  /// Reads the cell again from disk, discarding its changes (`flush`).
  cmd::CommandResult reload(cmd::Dispatcher& dispatcher);
  /// Keeps the edit state: the file on disk counts as seen, so the next save
  /// writes over it. A copy of the other program's version is kept first,
  /// whether a save was refused or not (Q-COLLAB-34; COLLAB-SYNC-004 says
  /// where); a refused save is then run again. When the copy or the save
  /// fails, the prompt stays and the next save is refused again.
  cmd::CommandResult keep_mine(cmd::Dispatcher& dispatcher);
  /// `diff saved:<cell> <cell>`; the prompt stays, because comparing decides
  /// nothing.
  cmd::CommandResult compare(cmd::Dispatcher& dispatcher);

 private:
  struct Entry {
    std::string cell;
    bool on_save = false;
  };
  [[nodiscard]] std::optional<std::string> changed_file(const std::string& cell) const;
  void queue(const std::string& cell, bool on_save);

  cmd::CommandResult keep_over(cmd::Dispatcher& dispatcher, const Entry& entry, const std::string& file);

  editor::EditorState& editor_;
  platform::FileSystem& files_;
  std::deque<Entry> queue_;
};

}  // namespace hefesto::shell
