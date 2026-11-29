// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop host of LVS runs (see lvs_job_host.hpp).
//
// Owner: SHELL (LVSFLOW, M9 R4).

#include "hefesto/shell/lvs_job_host.hpp"

#include <utility>

namespace hefesto::shell {

using Clock = std::chrono::steady_clock;

std::optional<InterruptCardView> lvs_job_card(const LvsJobState& state) {
  if (state.elapsed < kLongRunning) return std::nullopt;
  const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(state.elapsed).count();
  InterruptCardView card;
  card.title = "LVS " + state.document + " · " + std::to_string(seconds) + " s";
  card.detail = state.cancel_requested ? std::string{"Stopping after the current pair"} : state.progress;
  return card;
}

void LvsJobHost::set_pump(std::function<void()> pump, std::chrono::milliseconds interval) {
  pump_ = std::move(pump);
  interval_ = interval;
}

std::optional<LvsJobState> LvsJobHost::state() const {
  if (!busy()) return std::nullopt;
  LvsJobState out;
  {
    const std::lock_guard lock(mutex_);
    out.document = document_;
    out.progress = progress_;
    out.elapsed = Clock::now() - started_;
  }
  out.cancel_requested = cancel_requested_.load(std::memory_order_relaxed);
  return out;
}

bool LvsJobHost::request_cancel() noexcept {
  if (!busy()) return false;
  const std::lock_guard lock(mutex_);
  if (cancel_) cancel_->store(true);
  cancel_requested_.store(true, std::memory_order_relaxed);
  return true;
}

void LvsJobHost::run_started(std::string_view document, std::shared_ptr<std::atomic<bool>> cancel) {
  {
    const std::lock_guard lock(mutex_);
    document_ = std::string{document};
    progress_.clear();
    started_ = Clock::now();
    cancel_ = std::move(cancel);
  }
  cancel_requested_.store(false, std::memory_order_relaxed);
  busy_.store(true, std::memory_order_release);
}

void LvsJobHost::run_progress(const std::string& text) {
  const std::lock_guard lock(mutex_);
  progress_ = text;
}

void LvsJobHost::run_waiting() {
  if (pump_) pump_();
}

void LvsJobHost::run_ended(std::string_view document, const lvs::LvsResult& result) {
  busy_.store(false, std::memory_order_release);
  {
    const std::lock_guard lock(mutex_);
    cancel_.reset();
  }
  if (on_end_) on_end_(document, result);
}

}  // namespace hefesto::shell
