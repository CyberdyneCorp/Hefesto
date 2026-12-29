// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// reliability::Session: the reliability state of one session,
// editor::EditorState::reliability (openspec/changes/m10-reliability
// design D6, D8, D18; round 3):
//
//   - the network cache of "Power-grid network extraction" (design D6),
//     reused by every IR and EM run of the session;
//   - the run in progress, its cancel flag and the host that a desktop
//     shell plugs in so that `irdrop` and `emcheck` run in the background
//     with progress and cancellation ("The irdrop command", "The emcheck
//     command").
//
// The run itself goes to the session's task executor; the command thread
// waits for it, calling RunHost::run_waiting() about every wait_interval(),
// where the shell draws a frame and takes the Interrupt input (the LVS
// pattern of lvs/cmd/run_host.hpp). The host must not edit the layout
// database while a run is in progress: the run reads it.
//
// Toolkit-free; the shell owns the progress card.
//
// Owner: IR (shared with EM).

#pragma once

#include <atomic>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace hefesto::reliability {

class NetworkCache;

/// A desktop host of reliability runs (Session::host). Every call but
/// run_progress happens on the command thread; none may throw (a throwing
/// host is ignored, so that the worker never outlives its run).
class RunHost {
 public:
  RunHost() = default;
  RunHost(const RunHost&) = delete;
  RunHost& operator=(const RunHost&) = delete;
  RunHost(RunHost&&) = delete;
  RunHost& operator=(RunHost&&) = delete;
  virtual ~RunHost() = default;

  /// Before the run is submitted: `command` is `irdrop` or `emcheck`,
  /// `cancel` the session's cancel flag (set it to cancel the run).
  virtual void run_started(std::string_view command, std::shared_ptr<std::atomic<bool>> cancel) = 0;
  /// On the worker thread: one line per phase (`building network VDD (1/2)`,
  /// `solving`, `storing the run`, ...).
  virtual void run_progress(const std::string& text) = 0;
  /// About every wait_interval() while the command thread waits.
  virtual void run_waiting() = 0;
  [[nodiscard]] virtual std::chrono::milliseconds wait_interval() const { return std::chrono::milliseconds{50}; }
  /// After the run ended; `ok` is false when it failed or was cancelled.
  virtual void run_ended(std::string_view command, bool ok) = 0;
};

struct Session {
  Session();

  /// The analysis networks of this session (design D6). Shared so that the
  /// aggregate stays movable; never null.
  std::shared_ptr<NetworkCache> networks;
  /// The desktop host; nullptr: headless (the CLI, scripts, tests).
  RunHost* host = nullptr;
  /// The cancel flag of the run in progress; cleared when a run starts.
  std::shared_ptr<std::atomic<bool>> cancel;
  /// The command whose run is in progress (`irdrop`, `emcheck`).
  std::optional<std::string> running;
};

/// Requests the cancellation of the run in progress; false when none runs.
bool cancel_run(Session& session);

}  // namespace hefesto::reliability
