// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The flow process host (capability digital-flow-run "Launch", "Progress
// reporting", "Cancellation"; design D4, D9; Q-DIGITAL-23, -26). The core
// declares the interface only and never spawns: the POSIX implementation is
// platform_posix::PosixFlowProcessHost (posix_spawn in a new session or
// process group, output to a file, `/dev/null` input). A run process is not
// a child of a worker thread's lifetime: the host owns it, and a detached
// run outlives the app and is re-attached by PID and start time.
//
// Pacer is the injected time source of everything that waits (version query,
// login shell, cancellation, the watcher), so tests never sleep.
//
// Owner: RUN.

#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::digital::run {

/// A process environment, sorted by name.
using Environment = std::map<std::string, std::string>;

enum class Signal : std::uint8_t { interrupt, terminate, kill };

[[nodiscard]] std::string_view signal_name(Signal signal) noexcept;

/// One process to start: argv[0] is the program (a path, or a name looked up
/// on the environment's PATH), never a shell command line.
struct FlowLaunch {
  std::vector<std::string> argv;
  platform::Path working_directory;
  Environment environment;
  platform::Path stdout_path;                 // standard output (and error unless stderr_path is set)
  std::optional<platform::Path> stderr_path;  // separate standard error (the version query)

  friend bool operator==(const FlowLaunch&, const FlowLaunch&) = default;
};

/// What `.hefesto/runs/<tag>/process.json` records (Q-DIGITAL-23).
struct ProcessRecord {
  std::int64_t pid = 0;
  std::int64_t pgid = 0;
  std::string start_time;  // host-specific token: proc_pidinfo (macOS) or /proc/<pid>/stat field 22 (Linux)
  std::string launched;    // ISO 8601 with offset

  friend bool operator==(const ProcessRecord&, const ProcessRecord&) = default;
};

struct ProcessHandle {
  ProcessRecord record;
  bool child = false;  // started by this host (exit status known); false when re-attached

  friend bool operator==(const ProcessHandle&, const ProcessHandle&) = default;
};

struct ProcessState {
  bool running = true;
  /// Exit status once ended: the code, or 128 + the signal number. nullopt
  /// while running, and for a re-attached process (not our child).
  std::optional<int> exit_status;

  friend bool operator==(const ProcessState&, const ProcessState&) = default;
};

class FlowProcessHost {
 public:
  FlowProcessHost() = default;
  FlowProcessHost(const FlowProcessHost&) = delete;
  FlowProcessHost& operator=(const FlowProcessHost&) = delete;
  virtual ~FlowProcessHost() = default;

  /// False where external processes cannot run (iPadOS, sandboxed hosts).
  [[nodiscard]] virtual bool supported() const noexcept = 0;
  /// True when the host process runs with elevated privileges (root):
  /// launching is then refused with DIGITAL-RUN-008.
  [[nodiscard]] virtual bool elevated() const noexcept = 0;
  /// The host process's own environment (the login-environment fallback).
  [[nodiscard]] virtual Environment own_environment() const = 0;
  /// Starts the process in its own session or process group, standard
  /// input `/dev/null`, output appended to the launch's files.
  /// DIGITAL-RUN-001 when unsupported, DIGITAL-RUN-008 as root,
  /// DIGITAL-RUN-002 when the program cannot be started.
  [[nodiscard]] virtual diag::Outcome<ProcessHandle> start(const FlowLaunch& launch) = 0;
  /// Running or ended; never blocks. A child is reaped when it ends.
  [[nodiscard]] virtual ProcessState poll(const ProcessHandle& handle) = 0;
  /// Sends `signal` to the process group (after the PID-reuse check for a
  /// re-attached process). Signalling a group that is gone succeeds.
  [[nodiscard]] virtual diag::Status signal(const ProcessHandle& handle, Signal signal) = 0;
  /// A handle when a process with the record's PID and start time exists.
  [[nodiscard]] virtual std::optional<ProcessHandle> reattach(const ProcessRecord& record) = 0;
};

/// The core default: every start answers DIGITAL-RUN-001.
class UnsupportedFlowHost final : public FlowProcessHost {
 public:
  [[nodiscard]] bool supported() const noexcept override { return false; }
  [[nodiscard]] bool elevated() const noexcept override { return false; }
  [[nodiscard]] Environment own_environment() const override { return {}; }
  [[nodiscard]] diag::Outcome<ProcessHandle> start(const FlowLaunch& launch) override;
  [[nodiscard]] ProcessState poll(const ProcessHandle&) override { return {false, std::nullopt}; }
  [[nodiscard]] diag::Status signal(const ProcessHandle&, Signal) override { return diag::Done{}; }
  [[nodiscard]] std::optional<ProcessHandle> reattach(const ProcessRecord&) override { return std::nullopt; }
};

/// The time source of every wait (injected; tests advance a ManualPacer).
class Pacer {
 public:
  Pacer() = default;
  Pacer(const Pacer&) = delete;
  Pacer& operator=(const Pacer&) = delete;
  virtual ~Pacer() = default;

  [[nodiscard]] virtual std::chrono::steady_clock::time_point now() = 0;
  virtual void sleep_for(std::chrono::milliseconds duration) = 0;
};

/// std::chrono::steady_clock and std::this_thread::sleep_for.
class SystemPacer final : public Pacer {
 public:
  [[nodiscard]] std::chrono::steady_clock::time_point now() override;
  void sleep_for(std::chrono::milliseconds duration) override;
};

/// A pacer whose sleep only advances its clock (deterministic tests); the
/// optional hook runs after each sleep (a test's scripted process steps).
class ManualPacer final : public Pacer {
 public:
  [[nodiscard]] std::chrono::steady_clock::time_point now() override { return now_; }
  void sleep_for(std::chrono::milliseconds duration) override;
  void set_hook(std::function<void(std::chrono::steady_clock::time_point)> hook) { hook_ = std::move(hook); }

 private:
  std::chrono::steady_clock::time_point now_{};
  std::function<void(std::chrono::steady_clock::time_point)> hook_;
};

/// A short process run to completion with a timeout and an output limit
/// (the version query and the login shell): started through the host with
/// standard output and error in separate files under `scratch_dir`, polled
/// every 50 ms, its group killed at the timeout; the files are removed.
struct BoundedResult {
  std::optional<int> exit_status;  // nullopt when it timed out
  bool timed_out = false;
  bool truncated = false;          // an output file was larger than the limit
  std::string out;
  std::string err;
};
[[nodiscard]] diag::Outcome<BoundedResult> run_bounded(FlowProcessHost& host, platform::FileSystem& fs, Pacer& pacer,
                                                       FlowLaunch launch, const platform::Path& scratch_dir,
                                                       std::chrono::milliseconds timeout, std::uint64_t max_bytes);

}  // namespace hefesto::digital::run
