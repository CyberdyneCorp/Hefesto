// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop host of the M10 plot and route jobs: an Export Image run
// (File > "Export Image…") and a maze helper Route run (Options > Maze
// Router), so that the dialog's Stop and the panel's Interrupt take a click
// while the job goes (openspec/changes/m10-plot-route tasks 13.2, 13.3,
// design D16, D17; capabilities plot-output "Plot export from the desktop"
// and scripting-auxiliary-tools "Netlist maze-routing script"). It follows
// the long-job pattern of shell::MaskJobHost (M5 D16) by composition of the
// same parts:
//
//   - the Tcl commands of a job (`plot …`, `iroute route …`, the helper's
//     `goto`, `select`, …) run on the command thread, the thread of the
//     project's Tcl interpreter (script::Interpreter is bound to it), each
//     through command(); the host draws a frame (the pump, rate-limited to
//     the pump interval) after each command and whenever a command reports
//     while it runs: the host is a live sink of the Dispatcher for the
//     job's lifetime, so a writer's progress line (`plot pnm`'s "N% done")
//     pumps from inside the command;
//   - a pure step without Tcl (the PNG view export of an already built
//     scene, design D16) runs on a worker thread through run_on_worker()
//     while the calling thread pumps;
//   - the pump draws and dispatches the dialog's and the panel's input
//     under a ScriptInputBlock (the window's pump), so a click cannot start
//     another command: other script input stays blocked until the job ends
//     (any_busy() holds console lines as behind a script);
//   - request_cancel() (Stop, Interrupt, closing the window) records the
//     request, and sets the interrupt token (`ui::state(editor).
//     interrupt_pending`, Magic's SigInterruptPending) while a command or
//     the worker runs, so that command ends at its next check. Between two
//     commands the token is left alone (it would interrupt whatever command
//     runs next): the job reads cancel_requested() and decides (the export
//     skips its plot line, the helper ends after the current route,
//     Q-LEGACY-139);
//   - the end callback runs on the calling thread once the job returned;
//   - the destructor, even when called from the pump while a worker runs,
//     cancels and joins the worker; the job's frames on the calling thread
//     then return without touching the destroyed host.
//
// Toolkit-free and unit-tested (tests/unit/shell/plot_route_job_host_test.cpp);
// the worker never touches Raven or the interpreter.
//
// Owner: SHELL (openspec/changes/m10-plot-route/design.md D3).

#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "hefesto/cmd/command.hpp"

namespace hefesto::cmd {
class Dispatcher;
}

namespace hefesto::shell {

enum class PlotRouteJobKind : std::uint8_t {
  export_plot,  // `plot postscript|pnm|svg …` lines of Export Image
  export_png,   // the PNG view export: one pure step, not cancellable (D16)
  maze_route,   // a maze helper Route run
};

/// What a running (or the last) job shows.
struct PlotRouteJobState {
  PlotRouteJobKind kind = PlotRouteJobKind::export_plot;
  std::string label;  // the file ("inv.pnm") or the run ("Routing 3 nets")
  std::chrono::steady_clock::duration elapsed{};
  bool cancel_requested = false;
};

/// The failure of a job that cannot start because another job, or a
/// running script's frame, holds the input (SCRIPT-TCL-004, as
/// run_gui_script answers under a ScriptInputBlock).
[[nodiscard]] cmd::CommandResult job_input_blocked();

class PlotRouteJobHost {
 public:
  using Work = std::function<cmd::CommandResult()>;
  using OnEnd = std::function<void(const PlotRouteJobState& state, const cmd::CommandResult& result)>;

  /// `interrupt` is the session's interrupt token; `dispatcher`, when
  /// given, reports each command's diagnostics to the host as they are
  /// emitted (its live sinks), which pumps from inside a command.
  explicit PlotRouteJobHost(std::atomic<bool>& interrupt, cmd::Dispatcher* dispatcher = nullptr);
  ~PlotRouteJobHost();
  PlotRouteJobHost(const PlotRouteJobHost&) = delete;
  PlotRouteJobHost& operator=(const PlotRouteJobHost&) = delete;

  /// Called on the calling thread about every `interval` while a job runs
  /// (the window draws a frame there and dispatches input).
  void set_pump(std::function<void()> pump, std::chrono::milliseconds interval = std::chrono::milliseconds{50});
  /// Called on the calling thread when a job ended.
  void set_on_end(OnEnd on_end) { on_end_ = std::move(on_end); }

  /// Runs `work` as a job of `kind` on the calling thread. Refused
  /// (job_input_blocked) when a job of any host runs or a ScriptInputBlock
  /// is active (a frame drawn from inside a command).
  cmd::CommandResult run(PlotRouteJobKind kind, std::string_view label, const Work& work);
  /// One command of the running job: runs `command` with the interrupt
  /// token armed for Stop, then pumps when due (a Stop taken in that frame
  /// falls between two commands: the job reads cancel_requested()).
  cmd::CommandResult command(const Work& command);
  /// Runs a pure step (no Tcl, no layout database) on a worker thread while
  /// the calling thread pumps every interval; returns its result and
  /// rethrows its exception. Inside a job only.
  cmd::CommandResult run_on_worker(const Work& work);
  /// Pumps when a job runs, the interval has passed and this is the job's
  /// calling thread (a command's long loop may call it too).
  void checkpoint();

  /// Stop / Interrupt: true when a cancellable job runs (see the file comment).
  bool request_cancel() noexcept;

  [[nodiscard]] bool busy() const noexcept;
  /// The running job's Stop was asked for; after the job, the last job's.
  [[nodiscard]] bool cancel_requested() const noexcept;
  /// The running job, or nullopt.
  [[nodiscard]] std::optional<PlotRouteJobState> state() const;

  /// A job of any host runs (UI thread): the console holds typed lines and
  /// the other dialog does not start one.
  [[nodiscard]] static bool any_busy() noexcept;

 private:
  struct Shared;
  class LiveSink;
  class Scope;

  std::shared_ptr<Shared> shared_;
  cmd::Dispatcher* dispatcher_ = nullptr;
  OnEnd on_end_;
};

}  // namespace hefesto::shell
