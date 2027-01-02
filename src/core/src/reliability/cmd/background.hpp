// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Background runs of `irdrop` and `emcheck` (capability reliability-ir-drop
// "The irdrop command", reliability-em-check "The emcheck command"; design
// D8, D18; round 3, tasks 6.6 and 8.8): the run goes to the session's task
// executor, the command thread waits for it (letting the desktop host draw
// and take the Interrupt input), progress lines go to the host, and the
// session's cancel flag cancels it. Internal to the reliability area.
//
// Owner: IR (shared with EM).

#pragma once

#include <functional>
#include <string>
#include <string_view>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/reliability/common.hpp"

namespace hefesto::platform {
class TaskExecutor;
}

namespace hefesto::reliability {

struct Session;

/// What a stored run gives back to its command.
struct RunSummary {
  std::string id;
  platform::Path folder;
  bool flagged = false;  // IR: violations; EM: a `fail` item
};

using ProgressFn = std::function<void(const std::string&)>;
using RunWork = std::function<diag::Outcome<RunSummary>(const ProgressFn& progress, CancelToken cancel)>;

/// Runs `work` on `tasks` as Session::running = `command` and waits for it.
/// REL-CMD-005 when a run is already in progress (nothing is started);
/// REL-CMD-004 when the run was cancelled; an exception thrown by the work
/// becomes REL-CMD-002. The host (Session::host) is told when the run
/// starts, gets its progress lines and is called while the command thread
/// waits; it is told when the run ends.
[[nodiscard]] diag::Outcome<RunSummary> run_in_background(Session& session, platform::TaskExecutor& tasks,
                                                          std::string_view command, const RunWork& work);

/// Added in R4: a phase of a run that needs the command thread (the
/// co-simulation job of `irdrop -prepare`, which the session's job manager
/// runs): Session::running and the host are set as for a background run,
/// and `work` calls `waiting` while it waits; it returns false once the run
/// is cancelled.
using WaitFn = std::function<bool()>;
[[nodiscard]] diag::Outcome<std::string> run_waiting(
    Session& session, std::string_view command,
    const std::function<diag::Outcome<std::string>(const ProgressFn& progress, const WaitFn& waiting)>& work);

}  // namespace hefesto::reliability
