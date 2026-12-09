// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The POSIX ExternalToolRunner of hefesto-cli and the desktop on Linux and
// macOS (capability tapeout-signoff-checklist "KLayout deck invocation and
// report import"; openspec/changes/m13-tapeout-signoff/design.md D8,
// Q-TAPEOUT-61, -63): posix_spawnp with an argument vector (never a
// shell), a new process group, the environment additions, stdout and
// stderr to the request's log files (the last 1 MiB of each kept in the
// outcome), and a polling wait that honours the cancel flag and the
// timeout by sending SIGTERM to the whole group, then SIGKILL after 5 s.
//
// Owner: HOSTS (m13-tapeout-signoff).

#pragma once

#include <atomic>
#include <chrono>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/signoff/klayout/klayout.hpp"

namespace hefesto::cli {

class PosixExternalToolRunner final : public tapeout::signoff::ExternalToolRunner {
 public:
  /// `grace`: the wait between SIGTERM and SIGKILL (5 s; tests shorten it).
  explicit PosixExternalToolRunner(std::chrono::milliseconds grace = std::chrono::seconds{5}) noexcept : grace_(grace) {}

  [[nodiscard]] bool supported() const noexcept override { return true; }
  /// Fails (TAPEOUT-SIGNOFF-314) only when the program cannot be started.
  [[nodiscard]] diag::Outcome<tapeout::signoff::ToolOutcome> run(const tapeout::signoff::ToolRequest& request,
                                                                 const std::atomic<bool>& cancel,
                                                                 std::chrono::seconds timeout) override;

 private:
  std::chrono::milliseconds grace_;
};

}  // namespace hefesto::cli
