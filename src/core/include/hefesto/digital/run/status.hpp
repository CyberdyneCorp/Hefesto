// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Run status and cancellation (capability digital-flow-run "Run status",
// "Cancellation"; design D9; Q-DIGITAL-26, -27, -67).
//
// Owner: RUN.

#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "hefesto/digital/run/host.hpp"
#include "hefesto/digital/run/progress.hpp"

namespace hefesto::digital::run {

enum class RunStatus : std::uint8_t { running, succeeded, completed_with_errors, failed, cancelled };

/// "running", "succeeded", "completed with errors", "failed", "cancelled".
[[nodiscard]] std::string_view status_name(RunStatus status) noexcept;
[[nodiscard]] std::optional<RunStatus> parse_status(std::string_view text) noexcept;

/// The classification of an ended run (Q-DIGITAL-27, structural, no message
/// text matched). `exit_status` nullopt: the process was re-attached and its
/// status is unknown, so the run directory alone decides (Q-DIGITAL-67):
/// final/metrics.json with an empty error.log is succeeded, with errors
/// completed with errors, no final/metrics.json failed.
[[nodiscard]] RunStatus classify(std::optional<int> exit_status, const RunDirSnapshot& snapshot, bool cancelled);

/// One signal of a cancellation, `at` after the first.
struct SentSignal {
  Signal signal = Signal::interrupt;
  std::chrono::milliseconds at{0};

  friend bool operator==(const SentSignal&, const SentSignal&) = default;
};

struct CancelResult {
  std::vector<SentSignal> sent;
  bool ended = false;              // the process group is gone
  std::optional<int> exit_status;  // when the process was our child

  friend bool operator==(const CancelResult&, const CancelResult&) = default;
};

/// Interrupt, 10 s, terminate, 10 s, kill, each to the process group (the
/// same sequence in container mode; the container engine is never called),
/// stopping as soon as the process has ended. Polls every 100 ms.
[[nodiscard]] CancelResult cancel_sequence(FlowProcessHost& host, const ProcessHandle& handle, Pacer& pacer,
                                           std::chrono::milliseconds step = kCancelStep);

}  // namespace hefesto::digital::run
