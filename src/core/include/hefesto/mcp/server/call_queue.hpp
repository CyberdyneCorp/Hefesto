// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The session's call queue (capability agent-mcp-server "Call ordering and
// concurrency", "Cancellation, time limits and progress", "MCP input
// limits"; design D7, Q-AGENT-10, Q-AGENT-21): tool calls and resource
// reads of every connection of a session run one at a time in arrival
// order. At most 64 requests per connection are queued or running
// (MCP-LIMIT-006). cancel() removes a queued call or raises the running
// call's cancel signal. A watchdog raises the running call's signal at its
// deadline.
//
// Modes: `worker` runs the calls on a thread the queue owns (headless);
// `manual` runs them when the owner calls run_next() (the desktop drains
// the queue on its command thread between user commands; tests);
// `immediate` runs each call inside push() on the pushing thread
// (deterministic transcripts and fuzzing).
//
// Owner: PROTO (m11-agent-mcp-server design D3).

#pragma once

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/mcp/limits.hpp"
#include "hefesto/mcp/server/call_control.hpp"

namespace hefesto::mcp {

class CallQueue {
 public:
  enum class Mode : std::uint8_t { worker, manual, immediate };

  struct Job {
    std::uint64_t connection = 0;
    std::string id_key;                    // rpc::RequestId::key()
    std::shared_ptr<CancelSignal> cancel;  // never null
    std::function<void()> run;             // runs the call and writes its response
    std::function<void()> on_dropped;      // queued call removed without running (may be null)
  };

  explicit CallQueue(Mode mode = Mode::worker, Clock& clock = steady_clock(), Limits limits = {});
  ~CallQueue();
  CallQueue(const CallQueue&) = delete;
  CallQueue& operator=(const CallQueue&) = delete;

  /// Queues `job` (or runs it now in `immediate` mode). MCP-LIMIT-006 when
  /// its connection already has the maximum queued or running.
  [[nodiscard]] diag::Status push(Job job);

  enum class CancelResult : std::uint8_t { removed, signalled, unknown };
  /// Cancels the call `id_key` of `connection`: a queued one is removed
  /// (its on_dropped is not called: a cancelled call gets no response), a
  /// running one gets StopReason::cancelled.
  CancelResult cancel(std::uint64_t connection, const std::string& id_key);

  /// Sets the deadline the watchdog enforces for the running call of
  /// `connection` (called by the call itself when it starts).
  void arm_deadline(std::uint64_t connection, const std::string& id_key, Deadline deadline);
  /// Raises the running call's signal when its deadline passed (the
  /// watchdog calls it; tests with a fake clock call it directly).
  void check_deadlines();

  /// `manual` mode: runs the oldest queued call on this thread; false when
  /// none is queued.
  bool run_next();

  /// Removes `connection`'s queued calls (on_dropped is called), stops its
  /// running call with StopReason::shutdown and waits until it returned.
  void close_connection(std::uint64_t connection);

  /// Queued and running requests of `connection`. A call counts as
  /// running from the moment it leaves the queue (there is no instant at
  /// which a taken call is neither queued nor running).
  [[nodiscard]] std::size_t pending(std::uint64_t connection) const;

  /// Test seam: `hook` runs on the calling thread each time a call has
  /// become the running call and before it runs (tests delay or hold a
  /// call there to check that it is visible to pending() and cancel()).
  void on_call_start(std::function<void()> hook);

  /// `worker` mode: stops the worker and the watchdog after the running
  /// call (queued calls are dropped). Called by the destructor.
  void shutdown();

 private:
  struct Running {
    std::uint64_t connection = 0;
    std::string id_key;
    std::shared_ptr<CancelSignal> cancel;
    std::optional<Deadline> deadline;
  };

  void start_locked(const Job& job);
  void run_job(Job job);
  void worker_loop();
  void watchdog_loop();
  [[nodiscard]] std::optional<Job> take_locked();
  [[nodiscard]] std::size_t pending_locked(std::uint64_t connection) const;

  Mode mode_;
  Clock& clock_;
  Limits limits_;
  mutable std::mutex mutex_;
  std::condition_variable work_;
  std::condition_variable idle_;
  std::condition_variable watch_;
  std::deque<Job> queue_;
  std::optional<Running> running_;
  std::function<void()> on_start_;
  bool stopping_ = false;
  std::thread worker_;
  std::thread watchdog_;
};

}  // namespace hefesto::mcp
