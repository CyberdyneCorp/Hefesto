// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// What controls one running call (capability agent-mcp-server
// "Cancellation, time limits and progress"; design D7, Q-AGENT-21,
// Q-AGENT-22): the clock (a fake one in tests), the cancel signal set by
// `notifications/cancelled`, a deadline or shutdown, the deadline itself
// and the progress sink a tool reports to.
//
// Owner: PROTO (m11-agent-mcp-server design D3).

#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>

namespace hefesto::mcp {

/// The time source of the server: steady time for deadlines, rate windows
/// and progress throttling.
class Clock {
 public:
  using time_point = std::chrono::steady_clock::time_point;
  Clock() = default;
  Clock(const Clock&) = delete;
  Clock& operator=(const Clock&) = delete;
  virtual ~Clock() = default;
  [[nodiscard]] virtual time_point now() const = 0;
};

/// std::chrono::steady_clock.
class SteadyClock final : public Clock {
 public:
  [[nodiscard]] time_point now() const override { return std::chrono::steady_clock::now(); }
};

/// The process's steady clock (one shared instance).
[[nodiscard]] Clock& steady_clock();

/// A clock that moves only when a test advances it.
class FakeClock final : public Clock {
 public:
  [[nodiscard]] time_point now() const override;
  void advance(std::chrono::nanoseconds by);

 private:
  mutable std::mutex mutex_;
  time_point now_{};
};

/// Why a call is being stopped; the first reason set wins.
enum class StopReason : std::uint8_t { none, cancelled, deadline, shutdown };

/// The cancel signal of one call. request() may come from any thread (the
/// reader thread for `notifications/cancelled`, the watchdog for a
/// deadline, a signal handler's thread at shutdown). It also raises the
/// session's interrupt flag (`ui::state(editor).interrupt_pending`), so the
/// running command stops at its next interrupt check as an Interrupt would.
/// Tools check stopped() between the commands they run. Once commit()
/// succeeded the call's edits are kept and its result is sent: a later
/// request() is ignored (Q-AGENT-21).
class CancelSignal {
 public:
  CancelSignal() = default;
  explicit CancelSignal(std::atomic<bool>* interrupt_flag) noexcept : interrupt_(interrupt_flag) {}

  /// Records `reason` unless one is set or the call committed; raises the
  /// interrupt flag.
  void request(StopReason reason) noexcept;
  /// Marks the call committed unless a stop was requested first; false when
  /// one was (the caller then rolls the call back).
  [[nodiscard]] bool commit() noexcept;
  [[nodiscard]] bool committed() const noexcept { return reason_.load() == kCommitted; }
  [[nodiscard]] bool stopped() const noexcept {
    const StopReason r = reason_.load();
    return r != StopReason::none && r != kCommitted;
  }
  [[nodiscard]] StopReason reason() const noexcept {
    const StopReason r = reason_.load();
    return r == kCommitted ? StopReason::none : r;
  }
  /// The interrupt flag raised by request() (may be null).
  void set_interrupt_flag(std::atomic<bool>* flag) noexcept { interrupt_.store(flag); }
  /// True when request() raised the interrupt flag; the call's runner
  /// lowers it again once the call returned, so a late request does not
  /// interrupt the next command.
  [[nodiscard]] bool raised_interrupt() const noexcept { return raised_.load(); }
  /// Lowers the interrupt flag when request() raised it.
  void lower_interrupt() noexcept;

 private:
  // The internal state after commit(); never returned by reason().
  static constexpr auto kCommitted = static_cast<StopReason>(0xff);

  std::atomic<StopReason> reason_{StopReason::none};
  std::atomic<std::atomic<bool>*> interrupt_{nullptr};
  std::atomic<bool> raised_{false};
};

/// The time limit of one call: 30 s for `read` and `edit` calls, 600 s for
/// `run` calls, lowered (never raised) by the call's `timeout_s`.
struct Deadline {
  Clock::time_point at{};

  [[nodiscard]] bool passed(const Clock& clock) const { return clock.now() >= at; }
  /// `limit` from `start`, or `timeout_s` seconds when that is lower.
  /// A negative or non-finite `timeout_s` is ignored (the schema refuses it).
  [[nodiscard]] static Deadline after(Clock::time_point start, std::chrono::seconds limit,
                                      std::optional<double> timeout_s = std::nullopt);
};

/// Where a tool reports its progress (design D7). The server's sink sends
/// `notifications/progress` only when the request carried a progressToken,
/// at most every 250 ms, with a strictly increasing `progress`, and never
/// after the response.
class ProgressSink {
 public:
  ProgressSink() = default;
  ProgressSink(const ProgressSink&) = delete;
  ProgressSink& operator=(const ProgressSink&) = delete;
  virtual ~ProgressSink() = default;

  virtual void report(double progress, std::optional<double> total, std::string message) = 0;
};

}  // namespace hefesto::mcp
