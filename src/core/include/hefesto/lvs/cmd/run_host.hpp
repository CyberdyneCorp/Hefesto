// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The execution model's front ends (capability lvs-command "Execution
// model", "LVS status chip"; design D10, D16, D23; decision R3-11 of
// docs/decisions/m9-decision-table.md):
//
//   - RunHost: what a desktop shell plugs into lvs::Session::host so that
//     run_job does not leave the window frozen. The run still goes to the
//     session's task executor; the calling (command) thread waits for it by
//     calling run_waiting() about every wait_interval(), where the shell
//     draws a frame and takes the Interrupt input (the M5 progress pattern,
//     shell::MaskJobHost). The worker only reads the two circuits the
//     command built, so the layout database is not touched while it runs.
//   - The second-run rule (R3-11): a headless or core caller is refused
//     with LVS-CMD-008; the GUI asks the user to replace the running run,
//     which on confirmation is cancelled through the session's cancel flag
//     and the new run starts once it has ended; on refusal nothing changes.
//   - The layout edit hook that turns the status chip `LVS stale`.
//
// Toolkit-free; the shell owns the dialog and the frames.
//
// Owner: LVSCMD (LVSFLOW, M9 R4).

#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/lvs/hier/run.hpp"
#include "hefesto/lvs/session.hpp"

namespace hefesto::lvs {

/// A desktop host of LVS runs (lvs::Session::host). Every call but
/// run_progress happens on the command thread; none may throw (run_job
/// ignores what one throws, so that the worker never outlives its job).
class RunHost {
 public:
  RunHost() = default;
  RunHost(const RunHost&) = delete;
  RunHost& operator=(const RunHost&) = delete;
  RunHost(RunHost&&) = delete;
  RunHost& operator=(RunHost&&) = delete;
  virtual ~RunHost() = default;

  /// Before the run is submitted; `cancel` is the session's cancel flag.
  virtual void run_started(std::string_view document, std::shared_ptr<std::atomic<bool>> cancel) = 0;
  /// On the worker thread: `<k>/<n> <cell1> vs <cell2>` for each pair.
  virtual void run_progress(const std::string& text) = 0;
  /// About every wait_interval() while the command thread waits.
  virtual void run_waiting() = 0;
  [[nodiscard]] virtual std::chrono::milliseconds wait_interval() const { return std::chrono::milliseconds{50}; }
  /// After the result was recorded in the session and the run freed the
  /// document (Session::running is empty again).
  virtual void run_ended(std::string_view document, const LvsResult& result) = 0;
};

/// Who asks for a run: the headless tool, a script or the core API, or the
/// desktop GUI.
enum class FrontEnd : std::uint8_t { headless, gui };

/// What happens to a run requested while one is in progress (R3-11).
enum class SecondRun : std::uint8_t {
  start,    // nothing runs: start it
  refuse,   // headless and core: LVS-CMD-008
  confirm,  // GUI: ask the user to replace the running run
};

[[nodiscard]] SecondRun second_run(const Session& session, FrontEnd front_end) noexcept;

/// LVS-CMD-008 for the run in progress.
[[nodiscard]] diag::Diagnostic busy_error(const Session& session);

/// The GUI's question, naming the running document.
[[nodiscard]] std::string replace_question(const Session& session);

/// The user's answer to replace_question(). Confirmed: requests the
/// cancellation of the running run and returns true (the new run starts
/// once Session::running is empty). Declined, or nothing runs any more:
/// returns false and changes nothing (for a decline).
bool answer_replace(Session& session, bool confirmed);

/// The layout edit hook: `cell` was edited after the last runs. Every
/// document whose last run read that layout cell (its key, or one of
/// Session::layout_cells) is added to Session::changed. Returns how many
/// documents turned stale.
std::size_t note_layout_edit(Session& session, std::string_view cell);

/// Added in M9 R9: the input edit hook. An input netlist or `.sch` document
/// at `path` was changed in memory (an edit not yet saved, which the file
/// stamps cannot see). Every document whose last run read that file (one of
/// its Session::inputs, compared as normalized absolute paths) is added to
/// Session::changed, so its chip shows `LVS stale`; a new run clears it.
/// Returns how many documents turned stale.
std::size_t note_input_edit(Session& session, std::string_view path);

/// The document the status chip of the active layout `cell` shows: the
/// document of a run that read the cell (the most recent one when several
/// did); else the most recent run when it read no layout (a netlist-file
/// run, until `lvs -layout` lands); else nullopt (`LVS not run`).
[[nodiscard]] std::optional<std::string> chip_document(const Session& session, std::string_view cell);

}  // namespace hefesto::lvs
