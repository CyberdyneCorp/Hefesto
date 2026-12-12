// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// POSIX implementation of the digital flow's process host
// (digital::run::FlowProcessHost; capability digital-flow-run "Launch",
// "Progress reporting", "Cancellation"; m10-digital-flow design D9;
// Q-DIGITAL-23, -26). posix_spawn in a new session (POSIX_SPAWN_SETSID on
// macOS and glibc >= 2.26), else a new process group (POSIX_SPAWN_SETPGROUP,
// group 0); standard input `/dev/null`; standard output and error appended
// to the launch's files; no file descriptor of the host inherited (macOS:
// POSIX_SPAWN_CLOEXEC_DEFAULT; Linux: every host descriptor is close-on-exec
// or not inherited by the spawn actions). The start time of a process is
// proc_pidinfo's start time on macOS and field 22 of /proc/<pid>/stat on
// Linux; a re-attach succeeds only when PID and start time both match.
// Refuses to start while the host runs as root (DIGITAL-RUN-008).
//
// Owner: RUN.

#pragma once

#include <map>
#include <mutex>
#include <optional>
#include <string>

#include "hefesto/digital/run/host.hpp"

namespace hefesto::platform_posix {

class PosixFlowProcessHost final : public digital::run::FlowProcessHost {
 public:
  PosixFlowProcessHost();

  [[nodiscard]] bool supported() const noexcept override { return true; }
  [[nodiscard]] bool elevated() const noexcept override;
  [[nodiscard]] digital::run::Environment own_environment() const override;
  [[nodiscard]] diag::Outcome<digital::run::ProcessHandle> start(const digital::run::FlowLaunch& launch) override;
  [[nodiscard]] digital::run::ProcessState poll(const digital::run::ProcessHandle& handle) override;
  [[nodiscard]] diag::Status signal(const digital::run::ProcessHandle& handle, digital::run::Signal signal) override;
  [[nodiscard]] std::optional<digital::run::ProcessHandle> reattach(const digital::run::ProcessRecord& record) override;

  /// The start-time token of a live process; nullopt when there is none.
  [[nodiscard]] static std::optional<std::string> start_time_of(long pid);

  /// Tests: pretend the host runs as root.
  void set_elevated_for_test(bool elevated) noexcept { force_elevated_ = elevated; }

 private:
  [[nodiscard]] bool reaped(long pid);

  std::mutex mutex_;
  std::map<long, int> exited_;  // reaped children: pid -> exit status
  bool force_elevated_ = false;
};

}  // namespace hefesto::platform_posix
