// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The run progress view (board docs/design/mockups/DigitalFlowRun.dc.html
// pins 7-9; openspec/changes/m10-digital-flow task 10.4, design D9, D13,
// D14; capability digital-flow-run, requirements "Progress reporting",
// "Run status" and "Cancellation"):
//
//   - DigitalFlowWatcher: the desktop host of the long-lived run watcher.
//     Unlike DigitalJobHost's one-shot steps, it polls the run service on a
//     worker thread every 250 ms until the run ends or it is stopped, and
//     the UI thread takes the newest snapshot once per frame (coalesced).
//     The run's process is never a child of the worker: stopping the
//     watcher (detach, window close) leaves the run going.
//   - DigitalFlowProgressModel: the step line (ordinal, id, elapsed, total),
//     the fraction or an indeterminate bar (no bundled step list,
//     Q-DIGITAL-21), the log tail, warning and error counts, the live
//     metrics and, once the process ended, the status (Q-DIGITAL-27).
//     Cancel sends the interrupt, then a termination request 10 s later and
//     a kill 10 s after that while the process lives (Q-DIGITAL-26), timed
//     by an injected clock so tests need no sleeping; the view shows the
//     stage and the time to the next signal. Closing the window with an
//     active run asks: keep it running detached (re-attached when the
//     design opens again, Q-DIGITAL-23), cancel it and close once it ended,
//     or stay.
//
// Toolkit-free and unit-tested. Owner: SHELL.

#pragma once

#include <chrono>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/shell/digital_flow_service.hpp"

namespace hefesto::shell::digital {

class DigitalFlowWatcher {
 public:
  using Poll = std::function<RunSnapshot()>;

  explicit DigitalFlowWatcher(std::chrono::milliseconds interval = std::chrono::milliseconds{250});
  /// Stops and joins the worker (the run itself keeps going).
  ~DigitalFlowWatcher();
  DigitalFlowWatcher(const DigitalFlowWatcher&) = delete;
  DigitalFlowWatcher& operator=(const DigitalFlowWatcher&) = delete;

  /// Starts polling on a worker; false when it already watches a run.
  bool start(Poll poll);
  /// Stops polling and joins the worker.
  void stop();
  /// The worker is polling (it stops by itself after a snapshot of an ended run).
  [[nodiscard]] bool watching() const noexcept;
  /// UI thread: the newest snapshot since the last take, if any.
  [[nodiscard]] std::optional<RunSnapshot> take();

 private:
  struct Shared;
  std::shared_ptr<Shared> shared_;
};

enum class CancelStage : std::uint8_t { none, interrupted, terminated, killed };
enum class CloseChoice : std::uint8_t { keep_running, cancel_run, stay };

struct CloseDialog {
  std::string title;  // "A run is still active"
  std::string body;
  std::vector<std::pair<CloseChoice, std::string>> buttons;
};

/// "2 min 05 s", "45 s", "1 h 03 min".
[[nodiscard]] std::string elapsed_text(std::uint64_t seconds);

class DigitalFlowProgressModel {
 public:
  using Clock = std::function<std::chrono::steady_clock::time_point()>;
  /// The escalation delays of "Cancellation".
  static constexpr std::chrono::seconds kEscalation{10};

  DigitalFlowProgressModel(FlowRunService& service, DigitalFlowWatcher& watcher, Clock clock = {});

  /// Watches a started run.
  void attach(const RunHandle& run);
  /// Design open: re-attaches to the design's live run, if any.
  bool reattach(const std::string& design_dir);
  /// UI thread, once per frame: the newest snapshot, then the escalation.
  void pump();
  /// Applies one snapshot (pump's step; also the test entry for a snapshot sequence).
  void apply(const RunSnapshot& snapshot);

  [[nodiscard]] const std::optional<RunHandle>& run() const noexcept { return run_; }
  [[nodiscard]] bool active() const;
  [[nodiscard]] std::string step_line() const;
  [[nodiscard]] std::optional<double> fraction() const;  // nullopt: indeterminate
  [[nodiscard]] std::string fraction_text() const;       // "30 %", "step 12" when indeterminate
  [[nodiscard]] const std::vector<std::string>& log_tail() const noexcept { return snapshot_.log_tail; }
  [[nodiscard]] std::string counts_line() const;  // "▲ 12 warnings · ■ 0 errors"
  [[nodiscard]] const std::vector<std::pair<std::string, std::string>>& metrics() const noexcept {
    return snapshot_.metrics;
  }
  /// The ended run's status line ("● succeeded", "◆ cancelled · directory kept"); "" while active.
  [[nodiscard]] std::string status_line() const;
  [[nodiscard]] RunState state() const;

  /// Cancel: sends the interrupt (false when no active run or already cancelling).
  bool cancel();
  [[nodiscard]] CancelStage cancel_stage() const noexcept { return stage_; }
  /// "Interrupt sent · terminate in 7 s"; "" when not cancelling.
  [[nodiscard]] std::string cancel_line() const;

  /// The window may close now; otherwise close_dialog() asks.
  [[nodiscard]] bool can_close() const;
  [[nodiscard]] CloseDialog close_dialog() const;
  /// The dialog's answer: true when the window may close now.
  bool close(CloseChoice choice);
  /// "Cancel run" was chosen and the run has ended: the window closes now.
  [[nodiscard]] bool close_due() const { return close_when_ended_ && !active(); }

 private:
  void escalate();
  void finish();

  FlowRunService& service_;
  DigitalFlowWatcher& watcher_;
  Clock clock_;
  std::optional<RunHandle> run_;
  RunSnapshot snapshot_;
  CancelStage stage_ = CancelStage::none;
  std::chrono::steady_clock::time_point signalled_{};
  bool cancelled_ = false;  // the run ended after a cancel
  bool close_when_ended_ = false;
  bool detached_ = false;
};

}  // namespace hefesto::shell::digital
