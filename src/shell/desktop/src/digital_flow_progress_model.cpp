// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The run watcher host and the progress view (digital_flow_progress_model.hpp).
// Owner: SHELL.

#include "hefesto/shell/digital_flow_progress_model.hpp"

#include <condition_variable>
#include <mutex>
#include <thread>
#include <utility>

namespace hefesto::shell::digital {

// --- watcher -----------------------------------------------------------------------------------

struct DigitalFlowWatcher::Shared {
  std::chrono::milliseconds interval;
  std::mutex mutex;
  std::condition_variable wake;
  std::optional<RunSnapshot> latest;
  bool stop = false;
  bool watching = false;
  std::thread worker;

  explicit Shared(std::chrono::milliseconds i) : interval(i) {}
};

DigitalFlowWatcher::DigitalFlowWatcher(std::chrono::milliseconds interval)
    : shared_(std::make_shared<Shared>(interval)) {}

DigitalFlowWatcher::~DigitalFlowWatcher() { stop(); }

bool DigitalFlowWatcher::start(Poll poll) {
  if (watching()) return false;
  if (shared_->worker.joinable()) shared_->worker.join();  // ended by itself
  {
    const std::lock_guard lock(shared_->mutex);
    shared_->stop = false;
    shared_->watching = true;
    shared_->latest.reset();
  }
  std::shared_ptr<Shared> shared = shared_;
  shared_->worker = std::thread([shared, poll = std::move(poll)] {
    std::unique_lock lock(shared->mutex);
    while (!shared->stop) {
      lock.unlock();
      RunSnapshot snap;
      try {
        snap = poll();
      } catch (...) {
        snap.state = RunState::lost;
      }
      lock.lock();
      const bool ended = snap.state != RunState::running;
      shared->latest = std::move(snap);
      if (ended) break;
      shared->wake.wait_for(lock, shared->interval, [&shared] { return shared->stop; });
    }
    shared->watching = false;
  });
  return true;
}

void DigitalFlowWatcher::stop() {
  {
    const std::lock_guard lock(shared_->mutex);
    shared_->stop = true;
  }
  shared_->wake.notify_all();
  if (shared_->worker.joinable()) shared_->worker.join();
}

bool DigitalFlowWatcher::watching() const noexcept {
  const std::lock_guard lock(shared_->mutex);
  return shared_->watching;
}

std::optional<RunSnapshot> DigitalFlowWatcher::take() {
  const std::lock_guard lock(shared_->mutex);
  std::optional<RunSnapshot> out = std::move(shared_->latest);
  shared_->latest.reset();
  return out;
}

// --- progress view -----------------------------------------------------------------------------

std::string elapsed_text(std::uint64_t s) {
  const auto two = [](std::uint64_t v) { return (v < 10 ? "0" : "") + std::to_string(v); };
  if (s < 60) return std::to_string(s) + " s";
  if (s < 3600) return std::to_string(s / 60) + " min " + two(s % 60) + " s";
  return std::to_string(s / 3600) + " h " + two((s % 3600) / 60) + " min";
}

DigitalFlowProgressModel::DigitalFlowProgressModel(FlowRunService& service, DigitalFlowWatcher& watcher, Clock clock)
    : service_(service),
      watcher_(watcher),
      clock_(clock ? std::move(clock) : Clock{[] { return std::chrono::steady_clock::now(); }}) {}

void DigitalFlowProgressModel::attach(const RunHandle& run) {
  watcher_.stop();
  run_ = run;
  snapshot_ = RunSnapshot{};
  stage_ = CancelStage::none;
  cancelled_ = false;
  close_when_ended_ = false;
  detached_ = false;
  FlowRunService& service = service_;
  (void)watcher_.start([&service, run] { return service.poll(run); });
}

bool DigitalFlowProgressModel::reattach(const std::string& design_dir) {
  const std::optional<RunHandle> live = service_.reattach(design_dir);
  if (!live) return false;
  attach(*live);
  return true;
}

void DigitalFlowProgressModel::pump() {
  if (std::optional<RunSnapshot> snap = watcher_.take()) apply(*snap);
  escalate();
}

void DigitalFlowProgressModel::apply(const RunSnapshot& snapshot) {
  // A run that ended stays ended until the next attach: a snapshot the watcher took before the end
  // must not bring it back to running (and restart the cancel escalation).
  if (snapshot_.state != RunState::running) return;
  const bool was_active = active();
  snapshot_ = snapshot;
  if (was_active && snapshot_.state != RunState::running) finish();
}

void DigitalFlowProgressModel::finish() {
  if (stage_ == CancelStage::none || !run_) return;
  cancelled_ = true;  // "Run status": the user cancelled it
  service_.mark_cancelled(*run_);
}

bool DigitalFlowProgressModel::active() const { return run_.has_value() && !detached_ && snapshot_.state == RunState::running; }

RunState DigitalFlowProgressModel::state() const { return cancelled_ ? RunState::cancelled : snapshot_.state; }

std::string DigitalFlowProgressModel::step_line() const {
  if (!run_) return "No run";
  if (snapshot_.step_ordinal == 0) return "Starting " + run_->tag + "…";
  std::string line = "Step " + std::to_string(snapshot_.step_ordinal);
  if (snapshot_.total > 0) line += " of " + std::to_string(snapshot_.total);
  return line + " · " + snapshot_.step_id + " · " + elapsed_text(snapshot_.step_elapsed_s);
}

std::optional<double> DigitalFlowProgressModel::fraction() const {
  if (snapshot_.total == 0) return std::nullopt;
  const double f = static_cast<double>(snapshot_.finished) / static_cast<double>(snapshot_.total);
  return f > 1.0 ? 1.0 : f;
}

std::string DigitalFlowProgressModel::fraction_text() const {
  const std::optional<double> f = fraction();
  if (!f) return snapshot_.step_ordinal == 0 ? std::string{"…"} : "step " + std::to_string(snapshot_.step_ordinal);
  return std::to_string(static_cast<int>(*f * 100.0 + 0.5)) + " %";
}

std::string DigitalFlowProgressModel::counts_line() const {
  const auto plural = [](std::size_t n, const char* word) {
    return std::to_string(n) + " " + word + (n == 1 ? "" : "s");
  };
  return "▲ " + plural(snapshot_.warnings, "warning") + " · ■ " + plural(snapshot_.errors, "error");
}

std::string DigitalFlowProgressModel::status_line() const {
  if (!run_ || active()) return {};
  if (detached_) return "◆ running detached · re-attached when the design opens";
  const RunState s = state();
  std::string line = run_state_mark(s) + " " + run_state_text(s);
  if (snapshot_.exit_status) line += " · exit status " + std::to_string(*snapshot_.exit_status);
  if (s == RunState::cancelled) line += " · run folder kept; it can be resumed";
  return line;
}

// --- cancellation ------------------------------------------------------------------------------

bool DigitalFlowProgressModel::cancel() {
  if (!active() || stage_ != CancelStage::none) return false;
  (void)service_.signal(*run_, RunSignal::interrupt);
  stage_ = CancelStage::interrupted;
  signalled_ = clock_();
  return true;
}

void DigitalFlowProgressModel::escalate() {
  if (!active() || stage_ == CancelStage::none || stage_ == CancelStage::killed) return;
  if (clock_() - signalled_ < kEscalation) return;
  const bool terminate = stage_ == CancelStage::interrupted;
  (void)service_.signal(*run_, terminate ? RunSignal::terminate : RunSignal::kill);
  stage_ = terminate ? CancelStage::terminated : CancelStage::killed;
  signalled_ = clock_();
}

std::string DigitalFlowProgressModel::cancel_line() const {
  if (stage_ == CancelStage::none || !active()) return {};
  if (stage_ == CancelStage::killed) return "Kill sent to the run's process group";
  const auto left = std::chrono::duration_cast<std::chrono::seconds>(kEscalation - (clock_() - signalled_)).count();
  const std::string next = stage_ == CancelStage::interrupted ? "terminate" : "kill";
  const std::string sent = stage_ == CancelStage::interrupted ? "Interrupt sent" : "Terminate sent";
  return sent + " · " + next + " in " + std::to_string(left < 0 ? 0 : left) + " s";
}

// --- closing with an active run ----------------------------------------------------------------

bool DigitalFlowProgressModel::can_close() const { return !active(); }

CloseDialog DigitalFlowProgressModel::close_dialog() const {
  CloseDialog d;
  d.title = "A run is still active";
  d.body = (run_ ? run_->tag : std::string{}) +
           " is still running. Keep it running in the background and re-attach when the design opens again, or "
           "cancel it?";
  d.buttons = {{CloseChoice::keep_running, "Keep running"},
               {CloseChoice::cancel_run, "Cancel run"},
               {CloseChoice::stay, "Don't close"}};
  return d;
}

bool DigitalFlowProgressModel::close(CloseChoice choice) {
  if (!active()) return true;
  switch (choice) {
    case CloseChoice::keep_running:
      service_.detach(*run_);
      watcher_.stop();
      detached_ = true;
      return true;
    case CloseChoice::cancel_run:
      (void)cancel();
      close_when_ended_ = true;
      return false;  // closes once the run ended (can_close)
    case CloseChoice::stay:
      break;
  }
  return false;
}

}  // namespace hefesto::shell::digital
