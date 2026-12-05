// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Clocks, the cancel signal and deadlines of a call (design D7).
//
// Owner: PROTO (m11-agent-mcp-server design D3).

#include "hefesto/mcp/server/call_control.hpp"

#include <cmath>

namespace hefesto::mcp {

Clock& steady_clock() {
  static SteadyClock clock;
  return clock;
}

Clock::time_point FakeClock::now() const {
  const std::lock_guard lock{mutex_};
  return now_;
}

void FakeClock::advance(std::chrono::nanoseconds by) {
  const std::lock_guard lock{mutex_};
  now_ += by;
}

void CancelSignal::request(StopReason reason) noexcept {
  if (reason == StopReason::none) {
    return;
  }
  StopReason expected = StopReason::none;
  if (!reason_.compare_exchange_strong(expected, reason)) {
    return;
  }
  if (std::atomic<bool>* flag = interrupt_.load(); flag != nullptr) {
    flag->store(true);
    raised_.store(true);
  }
}

bool CancelSignal::commit() noexcept {
  StopReason expected = StopReason::none;
  return reason_.compare_exchange_strong(expected, kCommitted) || expected == kCommitted;
}

void CancelSignal::lower_interrupt() noexcept {
  if (!raised_.load()) {
    return;
  }
  if (std::atomic<bool>* flag = interrupt_.load(); flag != nullptr) {
    flag->store(false);
  }
}

Deadline Deadline::after(Clock::time_point start, std::chrono::seconds limit, std::optional<double> timeout_s) {
  Deadline deadline{start + limit};
  if (timeout_s && std::isfinite(*timeout_s) && *timeout_s >= 0.0 &&
      *timeout_s < static_cast<double>(limit.count())) {
    const auto lowered = std::chrono::duration_cast<std::chrono::steady_clock::duration>(
        std::chrono::duration<double>(*timeout_s));
    deadline.at = start + lowered;
  }
  return deadline;
}

}  // namespace hefesto::mcp
