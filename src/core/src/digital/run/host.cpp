// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The unsupported host, the pacers and run_bounded (run/host.hpp).
//
// Owner: RUN.

#include "hefesto/digital/run/host.hpp"

#include <thread>
#include <utility>

#include "hefesto/diag/codes.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/limits.hpp"

namespace hefesto::digital::run {

namespace {

constexpr std::chrono::milliseconds kBoundedPoll{50};

std::string read_output(platform::FileSystem& fs, const platform::Path& path, std::uint64_t max_bytes,
                        bool& truncated) {
  const auto size = fs.size(path);
  if (size && size.value() > max_bytes) {
    truncated = true;
  }
  const auto text = fs.read_at_most(path, to_size(max_bytes));
  return text ? text.value() : std::string{};
}

}  // namespace

std::string_view signal_name(Signal signal) noexcept {
  switch (signal) {
    case Signal::interrupt:
      return "interrupt";
    case Signal::terminate:
      return "terminate";
    case Signal::kill:
      return "kill";
  }
  return "kill";
}

diag::Outcome<ProcessHandle> UnsupportedFlowHost::start(const FlowLaunch&) {
  return diag::make(codes::kRunDesktopOnly,
                    "The digital flow runs only in the desktop app on Linux and macOS: this host cannot start "
                    "external processes.");
}

std::chrono::steady_clock::time_point SystemPacer::now() {
  return std::chrono::steady_clock::now();
}

void SystemPacer::sleep_for(std::chrono::milliseconds duration) {
  std::this_thread::sleep_for(duration);
}

void ManualPacer::sleep_for(std::chrono::milliseconds duration) {
  now_ += duration;
  if (hook_) {
    hook_(now_);
  }
}

diag::Outcome<BoundedResult> run_bounded(FlowProcessHost& host, platform::FileSystem& fs, Pacer& pacer,
                                         FlowLaunch launch, const platform::Path& scratch_dir,
                                         std::chrono::milliseconds timeout, std::uint64_t max_bytes) {
  if (auto made = fs.create_directories(scratch_dir); !made) {
    return made.error();
  }
  launch.stdout_path = scratch_dir / "stdout.txt";
  launch.stderr_path = scratch_dir / "stderr.txt";
  (void)fs.remove(launch.stdout_path);
  (void)fs.remove(*launch.stderr_path);
  auto started = host.start(launch);
  if (!started) {
    return started.error();
  }
  BoundedResult result;
  const auto deadline = pacer.now() + timeout;
  ProcessState state = host.poll(started.value());
  while (state.running && pacer.now() < deadline) {
    pacer.sleep_for(kBoundedPoll);
    state = host.poll(started.value());
  }
  if (state.running) {
    result.timed_out = true;
    (void)host.signal(started.value(), Signal::kill);
    for (int i = 0; i < 20 && host.poll(started.value()).running; ++i) {
      pacer.sleep_for(kBoundedPoll);
    }
  } else {
    result.exit_status = state.exit_status;
  }
  result.out = read_output(fs, launch.stdout_path, max_bytes, result.truncated);
  result.err = read_output(fs, *launch.stderr_path, max_bytes, result.truncated);
  (void)fs.remove(launch.stdout_path);
  (void)fs.remove(*launch.stderr_path);
  return result;
}

}  // namespace hefesto::digital::run
