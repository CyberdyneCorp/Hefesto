// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The digital-flow job host (digital_job_host.hpp). Owner: SHELL.

#include "hefesto/shell/digital_job_host.hpp"

#include <mutex>
#include <thread>
#include <utility>

namespace hefesto::shell::digital {

struct DigitalJobHost::Shared {
  mutable std::mutex mutex;  // everything below but the atomics
  std::string label;
  Progress progress;
  bool progress_new = false;
  bool finished = false;  // the work returned; the end is not delivered yet
  std::chrono::steady_clock::time_point started{};
  OnProgress on_progress;
  OnEnd on_end;
  std::thread worker;
  std::atomic<bool> cancel{false};
  std::atomic<bool> busy{false};
};

std::string progress_text(const Progress& progress) {
  if (progress.total == 0) return progress.step;
  const std::string count = std::to_string(progress.done) + " of " + std::to_string(progress.total) + " files";
  return progress.step.empty() ? count : progress.step + " · " + count;
}

std::optional<double> progress_fraction(const Progress& progress) {
  if (progress.total == 0) return std::nullopt;
  const double f = static_cast<double>(progress.done) / static_cast<double>(progress.total);
  return f > 1.0 ? 1.0 : f;
}

DigitalJobHost::DigitalJobHost() : shared_(std::make_shared<Shared>()) {}

DigitalJobHost::~DigitalJobHost() {
  shared_->cancel.store(true, std::memory_order_release);
  if (shared_->worker.joinable()) shared_->worker.join();
}

bool DigitalJobHost::start(std::string_view label, Work work, OnProgress on_progress, OnEnd on_end) {
  if (busy()) return false;
  if (shared_->worker.joinable()) shared_->worker.join();  // a finished job not polled yet
  {
    const std::lock_guard lock(shared_->mutex);
    shared_->label = std::string{label};
    shared_->progress = Progress{};
    shared_->progress_new = false;
    shared_->finished = false;
    shared_->started = std::chrono::steady_clock::now();
    shared_->on_progress = std::move(on_progress);
    shared_->on_end = std::move(on_end);
  }
  shared_->cancel.store(false, std::memory_order_release);
  shared_->busy.store(true, std::memory_order_release);
  std::shared_ptr<Shared> shared = shared_;
  shared_->worker = std::thread([shared, work = std::move(work)] {
    const ProgressSink sink = [&shared](const Progress& p) {
      const std::lock_guard lock(shared->mutex);
      shared->progress = p;
      shared->progress_new = true;
    };
    try {
      work(sink, shared->cancel);
    } catch (...) {  // a throwing step ends the job; the view model sees no plan
      shared->cancel.store(true, std::memory_order_release);
    }
    const std::lock_guard lock(shared->mutex);
    shared->finished = true;
  });
  return true;
}

void DigitalJobHost::poll() {
  std::optional<Progress> progress;
  bool finished = false;
  OnProgress on_progress;
  OnEnd on_end;
  {
    const std::lock_guard lock(shared_->mutex);
    if (shared_->progress_new) progress = shared_->progress;
    shared_->progress_new = false;
    finished = shared_->finished && shared_->busy.load(std::memory_order_acquire);
    on_progress = shared_->on_progress;
    if (finished) on_end = std::move(shared_->on_end);
  }
  if (progress && on_progress) on_progress(*progress);
  if (!finished) return;
  if (shared_->worker.joinable()) shared_->worker.join();
  const bool cancelled = shared_->cancel.load(std::memory_order_acquire);
  shared_->busy.store(false, std::memory_order_release);
  if (on_end) on_end(cancelled);
}

bool DigitalJobHost::request_cancel() noexcept {
  if (!busy()) return false;
  shared_->cancel.store(true, std::memory_order_release);
  return true;
}

bool DigitalJobHost::busy() const noexcept { return shared_->busy.load(std::memory_order_acquire); }

std::optional<DigitalJobState> DigitalJobHost::state() const {
  if (!busy()) return std::nullopt;
  const std::lock_guard lock(shared_->mutex);
  DigitalJobState s;
  s.label = shared_->label;
  s.progress = shared_->progress;
  s.elapsed = std::chrono::steady_clock::now() - shared_->started;
  s.cancel_requested = shared_->cancel.load(std::memory_order_acquire);
  return s;
}

void DigitalJobHost::wait() {
  if (shared_->worker.joinable()) shared_->worker.join();
  poll();
}

}  // namespace hefesto::shell::digital
