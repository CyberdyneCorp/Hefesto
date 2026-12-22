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
//   - LvsEditWatch: after each post-command update, a step made since the
//     last update (a new step, an undo or a redo) whose events name the edit
//     cell (UndoLog::changes_cell_since, SO-1, M9 R10) marks the
//     documents whose last run read that cell (lvs::note_layout_edit), so
//     the chip turns `LVS stale`; a new run clears it;
//   - LvsShellLink: what the main window owns. It installs the job host in
//     lvs::Session::host and removes it when destroyed.
//
// Added in M9 R9 (SHELL, task 17.2; board LVS-Browser.dc.html):
//   - LvsSchematicWatch: after each post-command update, a moved undo mark
//     of an open schematic document is an in-memory edit of that document;
//     the runs that read it as an input turn `LVS stale`
//     (lvs::note_input_edit, LVSCMD);
//   - LvsShellLink also keeps the result browser's document and result
//     (shown_document, shown_result) and draws the last `lvs probe`
//     (lvs::Session::probe) on the highlight layer after each command
//     (probe_view: what to zoom to, the schematic places; lvs_probe.hpp);
//   - schematic_lvs_line: the Schematic tab's `Run LVS` line.
//
// Toolkit-free and unit-tested; the dialog itself is the window's
// (Window::run_dialog through the `confirm` function).
//
// Owner: SHELL (LVSFLOW, M9 R4).

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/lvs/cmd/view_model.hpp"
#include "hefesto/schem/edit/edit_state.hpp"
#include "hefesto/shell/editing_models.hpp"
#include "hefesto/shell/lvs_job_host.hpp"
#include "hefesto/shell/lvs_probe.hpp"
#include "hefesto/shell/view_models.hpp"
#include "hefesto/undo/undo_log.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::platform {
class FileSystem;
}

namespace hefesto::schem {
struct Session;
}

namespace hefesto::shell {

/// The shell chip of an LVS status: ● match, ■ mismatch and error, ▲
/// cancelled and stale, ◆ (info) not run.
[[nodiscard]] StatusChip lvs_chip(const lvs::StatusChip& chip);

/// True when `line` starts an LVS run: its first command word is `lvs` (or
/// `::lvs`) and the second is not `probe`, or it is `schematic lvs` other
/// than the `-tolayout` and `-toschematic` cross-probes (M9 R9).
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

  /// After a post-command update: `log` is the undo log, `edit_cell` the
  /// edit cell (nullptr: none). The first call only takes the mark. A step
  /// made since the last call that changed the edit cell
  /// (UndoLog::changes_cell_since, decision SO-1, M9 R10) marks the
  /// documents whose last run read it; a step that changes no cell (a box
  /// change, a testbench edit, an `lvs probe`) does not. Returns the number
  /// of documents that turned stale.
  std::size_t note_update(const undo::UndoLog& log, const db::CellDef* edit_cell);

 private:
  lvs::Session& session_;
  std::optional<undo::StepMark> last_;
};

class LvsSchematicWatch {
 public:
  explicit LvsSchematicWatch(lvs::Session& session) : session_(session) {}

  /// After a post-command update: compares each open document's undo mark
  /// with the last one seen (a document seen for the first time is only
  /// recorded); a moved mark calls lvs::note_input_edit with the document's
  /// path. Returns the number of runs that turned stale.
  std::size_t note_update(const schem::Session& schematics);

 private:
  struct Mark {
    std::size_t position = 0;
    const void* step = nullptr;  // the record at position - 1
    friend bool operator==(const Mark&, const Mark&) = default;
  };
  lvs::Session& session_;
  std::map<schem::DocumentId, Mark> marks_;
};

/// What the last `lvs probe` shows (LvsShellLink::probe_view).
struct LvsProbeView {
  std::uint64_t generation = 0;  // lvs::Session::probe_generation it was drawn from
  bool active = false;           // a probe is shown (false after `lvs probe clear`)
  std::size_t areas = 0;         // the layout areas highlighted under the shown root
  std::size_t not_shown = 0;     // layout places not under the shown root
  bool truncated = false;        // more than kMaxProbeAreas tiles
  std::optional<db::Rect> zoom;  // the highlights' bounding box (root coordinates)
  std::vector<netlist::SchematicRef> schematic;  // the schematic places
  std::string message;           // "Net /x1/n3: 4 areas highlighted"
};

/// The Schematic tab's `Run LVS` (schematic-simulation-integration
/// "Schematic-driven LVS command"): `schematic lvs -layout <cell> [<setup>]`
/// (the active schematic against <cell>; without a setup the active
/// schematic PDK's netgen setup, R9-SCHEM-1; an unsaved document is refused,
/// R9-SCHEM-2), each argument one command word; nullopt without a schematic
/// path or a layout cell.
[[nodiscard]] std::optional<std::string> schematic_lvs_line(std::string_view cell, std::string_view schematic,
                                                            std::string_view setup = {});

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

  // --- M9 R9: result browser and cross-probing ---------------------------------------
  /// The document the chip shows (the browser shows the same); nullopt when
  /// no run applies.
  [[nodiscard]] std::optional<std::string> shown_document() const;
  /// Its last result, or nullptr.
  [[nodiscard]] const lvs::LvsResult* shown_result() const;
  /// The chip's state, without the shell's shape.
  [[nodiscard]] lvs::StatusChip core_chip() const;
  /// The schematic edit hook (the editor's post-command update).
  void after_schematic_update(const schem::Session& schematics) { (void)schematic_edits_.note_update(schematics); }
  /// Draws lvs::Session::probe when its generation moved (a probe or a
  /// clear since the last call): the layout places under the current
  /// window's root become the `lvs-probe` highlights. after_update() calls
  /// it; returns true when the probe changed.
  bool sync_probe();
  [[nodiscard]] const LvsProbeView& probe_view() const noexcept { return probe_view_; }
  [[nodiscard]] const LvsLayoutHighlight& highlight() const noexcept { return highlight_; }

 private:
  void request_redraw(const std::optional<db::Rect>& area);

  editor::EditorState& editor_;
  platform::FileSystem* files_;
  LvsJobHost jobs_;
  LvsReplaceFlow replace_;
  LvsEditWatch edits_;
  LvsSchematicWatch schematic_edits_;
  LvsLayoutHighlight highlight_;
  LvsProbeView probe_view_;
};

}  // namespace hefesto::shell
