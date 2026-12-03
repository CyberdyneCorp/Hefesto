// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop host of the M10 plot and route jobs (see plot_route_job_host.hpp).
//
// Owner: SHELL (openspec/changes/m10-plot-route/design.md D3).

#include "hefesto/shell/plot_route_job_host.hpp"

#include <condition_variable>
#include <exception>
#include <mutex>
#include <thread>
#include <utility>

#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/shell/gui_script.hpp"

namespace hefesto::shell {

namespace {

using Clock = std::chrono::steady_clock;

int running_jobs = 0;  // jobs of every host (UI thread only)

/// The end of a worker: set once on the worker, waited for on the caller.
class WorkerDone {
 public:
  void set() {
    {
      const std::lock_guard lock(mutex_);
      done_ = true;
    }
    cv_.notify_one();
  }
  /// Waits up to `interval`; true once set.
  bool wait_for(std::chrono::milliseconds interval) {
    std::unique_lock lock(mutex_);
    return cv_.wait_for(lock, interval, [this] { return done_; });
  }

 private:
  std::mutex mutex_;
  std::condition_variable cv_;
  bool done_ = false;
};

}  // namespace

cmd::CommandResult job_input_blocked() {
  return cmd::CommandResult::failure(diag::make(
      "SCRIPT-TCL-004", "a script is running: the layout takes no input until it ends (Interrupt stops it)"));
}

/// The state the job's frames keep alive: they hold a copy, so a host
/// destroyed from the pump leaves it to them.
struct PlotRouteJobHost::Shared {
  explicit Shared(std::atomic<bool>& token) : interrupt(token) {}

  std::atomic<bool>& interrupt;
  mutable std::mutex mutex;  // kind, label, started
  PlotRouteJobKind kind = PlotRouteJobKind::export_plot;
  std::string label;
  Clock::time_point started{};
  std::thread::id owner;  // the job's calling thread, which pumps
  std::atomic<bool> running{false};
  std::atomic<bool> cancel{false};
  std::atomic<int> armed{0};  // commands (or the worker) running in the job
  bool cancellable = true;
  bool destroyed = false;  // the host is gone (calling thread only)
  bool pumping = false;    // no pump from inside the pump
  std::function<void()> pump;
  std::chrono::milliseconds interval{50};
  Clock::time_point last_pump{};
  std::thread worker;  // run_on_worker's; joined by it or by the destructor
  std::unique_ptr<LiveSink> live;
  cmd::Dispatcher* dispatcher = nullptr;
};

/// The Dispatcher's live sink while a job runs: a command that reports
/// (a writer's progress line) gets a frame drawn.
class PlotRouteJobHost::LiveSink final : public diag::DiagnosticSink {
 public:
  explicit LiveSink(Shared& shared) : shared_(shared) {}
  void emit(const diag::Diagnostic& /*diagnostic*/) override { pump_if_due(shared_); }

  static void pump_if_due(Shared& s) {
    // A handler's worker reports too: only the calling thread pumps (its id
    // is published before `running`).
    if (!s.running.load(std::memory_order_acquire) || std::this_thread::get_id() != s.owner) return;
    const auto now = Clock::now();
    if (now - s.last_pump < s.interval) return;
    pump_now(s);
  }

  static void pump_now(Shared& s) {
    if (!s.pump || s.destroyed || s.pumping) return;
    s.last_pump = Clock::now();
    s.pumping = true;
    s.pump();
    s.pumping = false;
  }

 private:
  Shared& shared_;
};

PlotRouteJobHost::PlotRouteJobHost(std::atomic<bool>& interrupt, cmd::Dispatcher* dispatcher)
    : shared_(std::make_shared<Shared>(interrupt)), dispatcher_(dispatcher) {}

PlotRouteJobHost::~PlotRouteJobHost() {
  Shared& s = *shared_;
  s.destroyed = true;
  if (s.worker.joinable()) {
    // Called from the pump while run_on_worker waits: the worker ends at
    // its next check of the token, and its caller returns on its own.
    s.interrupt.store(true, std::memory_order_relaxed);
    s.worker.join();
    s.interrupt.store(false, std::memory_order_relaxed);  // no command is left to take it
  }
}

void PlotRouteJobHost::set_pump(std::function<void()> pump, std::chrono::milliseconds interval) {
  shared_->pump = std::move(pump);
  shared_->interval = interval;
}

/// The job's span on the calling thread: its published state, the live
/// sink and the job count, undone on every exit (an exception included).
class PlotRouteJobHost::Scope {
 public:
  Scope(Shared& s, PlotRouteJobKind kind, std::string_view label, cmd::Dispatcher* dispatcher) : s_(s) {
    {
      const std::lock_guard lock(s_.mutex);
      s_.kind = kind;
      s_.label = std::string{label};
      s_.started = Clock::now();
      s_.owner = std::this_thread::get_id();
    }
    s_.cancellable = kind != PlotRouteJobKind::export_png;
    s_.cancel.store(false, std::memory_order_relaxed);
    s_.last_pump = Clock::now();
    if (dispatcher != nullptr) {
      s_.live = std::make_unique<LiveSink>(s_);
      s_.dispatcher = dispatcher;
      s_.dispatcher->add_live_sink(*s_.live);
    }
    ++running_jobs;
    s_.running.store(true, std::memory_order_release);
  }
  ~Scope() {
    s_.running.store(false, std::memory_order_release);
    --running_jobs;
    if (s_.live) {
      s_.dispatcher->remove_live_sink(*s_.live);
      s_.live.reset();
    }
  }
  Scope(const Scope&) = delete;
  Scope& operator=(const Scope&) = delete;

 private:
  Shared& s_;
};

cmd::CommandResult PlotRouteJobHost::run(PlotRouteJobKind kind, std::string_view label, const Work& work) {
  if (running_jobs > 0 || ScriptInputBlock::active()) return job_input_blocked();
  const std::shared_ptr<Shared> keep = shared_;  // `this` may go during the job
  cmd::CommandResult result;
  {
    const Scope scope(*keep, kind, label, dispatcher_);
    result = work();
  }
  if (keep->destroyed) return result;
  if (on_end_) {
    on_end_(PlotRouteJobState{kind, std::string{label}, Clock::now() - keep->started, cancel_requested()}, result);
  }
  return result;
}

cmd::CommandResult PlotRouteJobHost::command(const Work& command) {
  const std::shared_ptr<Shared> keep = shared_;
  Shared& s = *keep;
  s.armed.fetch_add(1, std::memory_order_acq_rel);
  cmd::CommandResult result = command();
  s.armed.fetch_sub(1, std::memory_order_acq_rel);
  // The frame after the command: a Stop taken here falls between two
  // commands, so the job sees it before it issues the next one.
  LiveSink::pump_if_due(s);
  return result;
}

cmd::CommandResult PlotRouteJobHost::run_on_worker(const Work& work) {
  const std::shared_ptr<Shared> keep = shared_;
  Shared& s = *keep;
  cmd::CommandResult result;
  std::exception_ptr error;
  WorkerDone done;
  s.armed.fetch_add(1, std::memory_order_acq_rel);
  s.worker = std::thread([&] {
    try {
      result = work();
    } catch (...) {
      error = std::current_exception();
    }
    done.set();
  });
  while (!done.wait_for(s.interval)) LiveSink::pump_now(s);
  if (s.worker.joinable()) s.worker.join();  // else the destructor joined it
  s.armed.fetch_sub(1, std::memory_order_acq_rel);
  if (s.cancel.load(std::memory_order_relaxed)) s.interrupt.store(false, std::memory_order_relaxed);  // no command took it
  if (error) std::rethrow_exception(error);
  return result;
}

void PlotRouteJobHost::checkpoint() {
  LiveSink::pump_if_due(*shared_);
}

bool PlotRouteJobHost::request_cancel() noexcept {
  Shared& s = *shared_;
  if (!s.running.load(std::memory_order_acquire) || !s.cancellable) return false;
  s.cancel.store(true, std::memory_order_relaxed);
  if (s.armed.load(std::memory_order_acquire) > 0) s.interrupt.store(true, std::memory_order_relaxed);
  return true;
}

bool PlotRouteJobHost::busy() const noexcept {
  return shared_->running.load(std::memory_order_acquire);
}

bool PlotRouteJobHost::cancel_requested() const noexcept {
  return shared_->cancel.load(std::memory_order_relaxed);
}

std::optional<PlotRouteJobState> PlotRouteJobHost::state() const {
  if (!busy()) return std::nullopt;
  const Shared& s = *shared_;
  const std::lock_guard lock(s.mutex);
  return PlotRouteJobState{s.kind, s.label, Clock::now() - s.started, cancel_requested()};
}

bool PlotRouteJobHost::any_busy() noexcept {
  return running_jobs > 0;
}

}  // namespace hefesto::shell
