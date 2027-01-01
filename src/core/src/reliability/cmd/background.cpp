// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Background runs of `irdrop` and `emcheck` and reliability::Session
// (design D8, D18; round 3).
//
// Owner: IR (shared with EM).

#include "reliability/cmd/background.hpp"

#include <atomic>
#include <chrono>
#include <exception>
#include <future>
#include <memory>
#include <string>
#include <utility>

#include "hefesto/platform/task_executor.hpp"
#include "hefesto/reliability/codes.hpp"
#include "hefesto/reliability/network/network.hpp"
#include "hefesto/reliability/session.hpp"

namespace hefesto::reliability {

namespace {

using Result = diag::Outcome<RunSummary>;

/// Clears Session::running when the run ends, however it ends.
class RunningGuard {
 public:
  RunningGuard(Session& session, std::string_view command) : session_(session) {
    session_.running = std::string{command};
  }
  RunningGuard(const RunningGuard&) = delete;
  RunningGuard& operator=(const RunningGuard&) = delete;
  RunningGuard(RunningGuard&&) = delete;
  RunningGuard& operator=(RunningGuard&&) = delete;
  ~RunningGuard() { session_.running.reset(); }

 private:
  Session& session_;
};

Result failed(const std::string& why) {
  return diag::make_native(codes::kCmdFile, "the reliability run failed: " + why);
}

/// The work on the worker thread; a task must not throw.
void run_task(const RunWork& work, const ProgressFn& progress, CancelToken cancel, std::promise<Result>& done) {
  try {
    done.set_value(work(progress, cancel));
  } catch (const std::exception& e) {
    done.set_value(failed(e.what()));
  } catch (...) {
    done.set_value(failed("unknown error"));
  }
}

/// Waits for `future`, letting the host draw about every interval. A host
/// that throws is ignored: the task refers to the caller's work, so the wait
/// must not end before the task does.
Result wait_for(std::future<Result>& future, RunHost* host) {
  if (host != nullptr) {
    const auto interval = host->wait_interval();
    while (future.wait_for(interval) != std::future_status::ready) {
      try {
        host->run_waiting();
      } catch (...) {  // NOLINT(bugprone-empty-catch): see above
      }
    }
  }
  return future.get();
}

ProgressFn progress_of(RunHost* host) {
  return [host](const std::string& text) {
    if (host == nullptr) {
      return;
    }
    try {
      host->run_progress(text);
    } catch (...) {  // NOLINT(bugprone-empty-catch): a host must not throw
    }
  };
}

diag::Diagnostic busy(std::string_view command, const std::string& running) {
  return diag::make_native(codes::kCmdBusy, std::string{command} + ": a reliability run (" + running +
                                                ") is in progress; wait for it or cancel it");
}

void start(RunHost* host, std::string_view command, const std::shared_ptr<std::atomic<bool>>& cancel) {
  if (host == nullptr) {
    return;
  }
  try {
    host->run_started(command, cancel);
  } catch (...) {  // NOLINT(bugprone-empty-catch): a host must not throw
  }
}

void tell(RunHost* host, std::string_view command, bool ok) {
  if (host == nullptr) {
    return;
  }
  try {
    host->run_ended(command, ok);
  } catch (...) {  // NOLINT(bugprone-empty-catch): a host must not throw
  }
}

}  // namespace

Session::Session()
    : networks(std::make_shared<NetworkCache>()), cancel(std::make_shared<std::atomic<bool>>(false)) {}

bool cancel_run(Session& session) {
  if (!session.running) {
    return false;
  }
  session.cancel->store(true);
  return true;
}

diag::Outcome<std::string> run_waiting(
    Session& session, std::string_view command,
    const std::function<diag::Outcome<std::string>(const ProgressFn&, const WaitFn&)>& work) {
  if (session.running) {
    return busy(command, *session.running);
  }
  const RunningGuard guard{session, command};
  session.cancel->store(false);
  RunHost* host = session.host;
  start(host, command, session.cancel);
  auto last = std::chrono::steady_clock::now();
  const WaitFn waiting = [&] {
    const auto now = std::chrono::steady_clock::now();
    if (host != nullptr && now - last >= host->wait_interval()) {
      last = now;
      try {
        host->run_waiting();
      } catch (...) {  // NOLINT(bugprone-empty-catch): a host must not throw
      }
    }
    return !session.cancel->load();
  };
  auto result = work(progress_of(host), waiting);
  tell(host, command, result.ok());
  return result;
}

Result run_in_background(Session& session, platform::TaskExecutor& tasks, std::string_view command,
                         const RunWork& work) {
  if (session.running) {
    return busy(command, *session.running);
  }
  const RunningGuard guard{session, command};
  session.cancel->store(false);
  const std::shared_ptr<std::atomic<bool>> flag = session.cancel;
  RunHost* host = session.host;
  start(host, command, flag);
  Result result = failed("not run");
  try {
    // The task owns the promise and the flag: a task the executor destroys
    // unrun breaks the promise, and future.get() throws instead of waiting.
    auto done = std::make_shared<std::promise<Result>>();
    auto future = done->get_future();
    tasks.submit([&work, progress = progress_of(host), flag, promise = std::move(done)] {
      run_task(work, progress, CancelToken{flag.get()}, *promise);
    });
    result = wait_for(future, host);
  } catch (const std::exception& e) {
    result = failed(e.what());
  }
  if (!result.ok() && flag->load()) {
    result = diag::make_native(codes::kCmdCancelled, std::string{command} + ": the run was cancelled; nothing is "
                                                                            "stored");
  }
  tell(host, command, result.ok());
  return result;
}

}  // namespace hefesto::reliability
