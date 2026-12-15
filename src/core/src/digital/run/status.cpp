// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Run status and the cancellation sequence (run/status.hpp).
//
// Owner: RUN.

#include "hefesto/digital/run/status.hpp"

#include <array>

namespace hefesto::digital::run {

namespace {

constexpr std::chrono::milliseconds kCancelPoll{100};

/// Waits up to `wait` for the process to end; true when it did.
bool wait_ended(FlowProcessHost& host, const ProcessHandle& handle, Pacer& pacer, std::chrono::milliseconds wait,
                CancelResult& result) {
  const auto deadline = pacer.now() + wait;
  for (;;) {
    const ProcessState state = host.poll(handle);
    if (!state.running) {
      result.exit_status = state.exit_status;
      return true;
    }
    if (pacer.now() >= deadline) {
      return false;
    }
    pacer.sleep_for(kCancelPoll);
  }
}

}  // namespace

std::string_view status_name(RunStatus status) noexcept {
  switch (status) {
    case RunStatus::running:
      return "running";
    case RunStatus::succeeded:
      return "succeeded";
    case RunStatus::completed_with_errors:
      return "completed with errors";
    case RunStatus::failed:
      return "failed";
    case RunStatus::cancelled:
      return "cancelled";
  }
  return "failed";
}

std::optional<RunStatus> parse_status(std::string_view text) noexcept {
  for (const RunStatus s : {RunStatus::running, RunStatus::succeeded, RunStatus::completed_with_errors,
                            RunStatus::failed, RunStatus::cancelled}) {
    if (status_name(s) == text) {
      return s;
    }
  }
  return std::nullopt;
}

RunStatus classify(std::optional<int> exit_status, const RunDirSnapshot& snapshot, bool cancelled) {
  if (cancelled) {
    return RunStatus::cancelled;
  }
  const bool errors = snapshot.error_log_bytes > 0;
  if (!exit_status) {  // re-attached: the run directory decides (Q-DIGITAL-67)
    if (!snapshot.has_final_metrics) {
      return RunStatus::failed;
    }
    return errors ? RunStatus::completed_with_errors : RunStatus::succeeded;
  }
  if (*exit_status == 0) {
    return snapshot.has_final_metrics ? RunStatus::succeeded : RunStatus::failed;
  }
  return snapshot.has_final_metrics && errors ? RunStatus::completed_with_errors : RunStatus::failed;
}

CancelResult cancel_sequence(FlowProcessHost& host, const ProcessHandle& handle, Pacer& pacer,
                             std::chrono::milliseconds step) {
  CancelResult result;
  const auto start = pacer.now();
  constexpr std::array<Signal, 3> kSequence{Signal::interrupt, Signal::terminate, Signal::kill};
  for (const Signal signal : kSequence) {
    if (const ProcessState state = host.poll(handle); !state.running) {
      result.ended = true;
      result.exit_status = state.exit_status;
      break;
    }
    (void)host.signal(handle, signal);
    result.sent.push_back({signal, std::chrono::duration_cast<std::chrono::milliseconds>(pacer.now() - start)});
    if (wait_ended(host, handle, pacer, step, result)) {
      result.ended = true;
      break;
    }
  }
  return result;
}

}  // namespace hefesto::digital::run
