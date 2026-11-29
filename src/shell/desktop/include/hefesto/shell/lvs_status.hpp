// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop's LVS state (capability lvs-command "Execution model", "LVS
// status chip"; openspec/changes/m9-lvs-simulation design D16, D23,
// decision R3-11; tasks.md 12.3, 17.2):
//
//   - lvs_chip: the top bar's chip from lvs::layout_chip (six states: `LVS
//     not run`, `LVS match`, `LVS mismatch (<n>)`, `LVS error`, `LVS
//     cancelled`, `LVS stale`), with a shape for each (never color only);
//   - LvsReplaceFlow (R3-11): an `lvs` line entered while a run is in
//     progress asks the user to replace it (lvs::second_run, FrontEnd::gui).
//     Confirmed: the running run is cancelled (session cancel flag) and the
//     line runs once that run has ended (take_ready). Declined: nothing
//     changes and the line is dropped. Scripts and the headless tool get
//     LVS-CMD-008 from the command instead;
//   - LvsEditWatch: after each post-command update, a moved undo log (a new
//     step, an undo or a redo) is an edit of the edit cell, which marks the
//     documents whose last run read that cell (lvs::note_layout_edit), so
//     the chip turns `LVS stale`; a new run clears it;
//   - LvsShellLink: what the main window owns. It installs the job host in
//     lvs::Session::host and removes it when destroyed.
//
// Toolkit-free and unit-tested; the dialog itself is the window's
// (Window::run_dialog through the `confirm` function).
//
// Owner: SHELL (LVSFLOW, M9 R4).

#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include "hefesto/lvs/cmd/view_model.hpp"
#include "hefesto/shell/editing_models.hpp"
#include "hefesto/shell/lvs_job_host.hpp"
#include "hefesto/shell/view_models.hpp"
#include "hefesto/undo/undo_log.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::platform {
class FileSystem;
}

namespace hefesto::shell {

/// The shell chip of an LVS status: ● match, ■ mismatch and error, ▲
/// cancelled and stale, ◆ (info) not run.
[[nodiscard]] StatusChip lvs_chip(const lvs::StatusChip& chip);

/// True when the first command word of `line` is `lvs` (or `::lvs`).
[[nodiscard]] bool is_lvs_line(std::string_view line);

/// The answer index of "Replace" in lvs_replace_dialog (Window::run_dialog
/// returns it + 1).
inline constexpr std::size_t kLvsReplaceAnswer = 1;

/// The replace question: "Replace" and the default "Keep running" (Return
/// and Escape keep the running run).
[[nodiscard]] PromptDialog lvs_replace_dialog(std::string_view question);

/// What became of a line offered to LvsReplaceFlow.
enum class LvsLineAction : unsigned char {
  run,        // no run is in progress (or not an `lvs` line): run it now
  replacing,  // confirmed: the running run stops; the line runs after it
  kept,       // declined: the running run goes on; the line is dropped
};

class LvsReplaceFlow {
 public:
  /// `confirm` shows the dialog and returns true for "Replace".
  using Confirm = std::function<bool(const PromptDialog&)>;

  LvsReplaceFlow(lvs::Session& session, Confirm confirm);

  /// Offers a line the GUI is about to run (command bar, menus).
  LvsLineAction offer(const std::string& line);
  /// The line of a confirmed replacement once the cancelled run has ended
  /// (then forgotten); nullopt while it runs or when none waits.
  [[nodiscard]] std::optional<std::string> take_ready();
  [[nodiscard]] bool waiting() const noexcept { return pending_.has_value(); }

 private:
  lvs::Session& session_;
  Confirm confirm_;
  std::optional<std::string> pending_;
};

class LvsEditWatch {
 public:
  explicit LvsEditWatch(lvs::Session& session) : session_(session) {}

  /// After a post-command update: `now` is the undo log's mark, `edit_cell`
  /// the edit cell's name (empty: none). The first call only takes the
  /// mark. Returns the number of documents that turned stale.
  std::size_t note_update(const undo::StepMark& now, std::string_view edit_cell);

 private:
  lvs::Session& session_;
  std::optional<undo::StepMark> last_;
};

class LvsShellLink {
 public:
  /// `files` checks the run's input files for the chip (may be nullptr).
  LvsShellLink(editor::EditorState& editor, platform::FileSystem* files, LvsReplaceFlow::Confirm confirm);
  ~LvsShellLink();
  LvsShellLink(const LvsShellLink&) = delete;
  LvsShellLink& operator=(const LvsShellLink&) = delete;

  [[nodiscard]] LvsJobHost& jobs() noexcept { return jobs_; }
  [[nodiscard]] bool busy() const noexcept { return jobs_.busy(); }

  /// The GUI is about to run `line`: nullopt to run it, else the status
  /// message of a line the flow took (replacing or kept).
  std::optional<std::string> intercept(const std::string& line);
  /// The line of a confirmed replacement, once its run may start; nullopt
  /// while `blocked` (a command or a script runs on this thread).
  [[nodiscard]] std::optional<std::string> take_ready_line(bool blocked = false) {
    return blocked ? std::nullopt : replace_.take_ready();
  }
  /// The editor's post-command update ran (the edit hook).
  void after_update();
  /// The chip of the layout shown in the current window.
  [[nodiscard]] StatusChip chip() const;

 private:
  editor::EditorState& editor_;
  platform::FileSystem* files_;
  LvsJobHost jobs_;
  LvsReplaceFlow replace_;
  LvsEditWatch edits_;
};

}  // namespace hefesto::shell
