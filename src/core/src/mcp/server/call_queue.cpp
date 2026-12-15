// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// CallQueue: one call at a time, FIFO across connections, 64 per
// connection, cancellation and the deadline watchdog (design D7).
//
// Owner: PROTO (m11-agent-mcp-server design D3).

#include "hefesto/mcp/server/call_queue.hpp"

#include <algorithm>
#include <utility>

#include "hefesto/mcp/codes.hpp"

namespace hefesto::mcp {

namespace {

// How often the watchdog looks at the clock while a deadline is armed (a
// fake clock moves without notifying it).
constexpr std::chrono::milliseconds kWatchdogPoll{20};

}  // namespace

CallQueue::CallQueue(Mode mode, Clock& clock, Limits limits) : mode_(mode), clock_(clock), limits_(limits) {
  if (mode_ == Mode::worker) {
    worker_ = std::thread([this] { worker_loop(); });
    watchdog_ = std::thread([this] { watchdog_loop(); });
  }
}

CallQueue::~CallQueue() {
  shutdown();
}

std::size_t CallQueue::pending(std::uint64_t connection) const {
  const std::lock_guard lock{mutex_};
  return pending_locked(connection);
}

std::size_t CallQueue::pending_locked(std::uint64_t connection) const {
  const auto queued = std::count_if(queue_.begin(), queue_.end(),
                                    [&](const Job& job) { return job.connection == connection; });
  const bool running = running_ && running_->connection == connection;
  return static_cast<std::size_t>(queued) + (running ? 1U : 0U);
}

void CallQueue::on_call_start(std::function<void()> hook) {
  const std::lock_guard lock{mutex_};
  on_start_ = std::move(hook);
}

diag::Status CallQueue::push(Job job) {
  {
    std::unique_lock lock{mutex_};
    if (pending_locked(job.connection) >= limits_.max_pending_per_connection) {
      return diag::make(codes::kQueueLimit, "Too many requests queued or running on this connection (" +
                                                std::to_string(limits_.max_pending_per_connection) + ").");
    }
    if (mode_ == Mode::immediate) {
      start_locked(job);
      lock.unlock();
      run_job(std::move(job));
      return diag::Done{};
    }
    if (stopping_) {
      return diag::make(codes::kQueueLimit, "The session is shutting down.");
    }
    queue_.push_back(std::move(job));
  }
  work_.notify_one();
  return diag::Done{};
}

CallQueue::CancelResult CallQueue::cancel(std::uint64_t connection, const std::string& id_key) {
  const std::lock_guard lock{mutex_};
  const auto it = std::find_if(queue_.begin(), queue_.end(), [&](const Job& job) {
    return job.connection == connection && job.id_key == id_key;
  });
  if (it != queue_.end()) {
    queue_.erase(it);
    return CancelResult::removed;
  }
  if (running_ && running_->connection == connection && running_->id_key == id_key) {
    running_->cancel->request(StopReason::cancelled);
    return CancelResult::signalled;
  }
  return CancelResult::unknown;
}

void CallQueue::arm_deadline(std::uint64_t connection, const std::string& id_key, Deadline deadline) {
  {
    const std::lock_guard lock{mutex_};
    if (!running_ || running_->connection != connection || running_->id_key != id_key) {
      return;
    }
    running_->deadline = deadline;
  }
  watch_.notify_all();
}

void CallQueue::check_deadlines() {
  const std::lock_guard lock{mutex_};
  if (running_ && running_->deadline && running_->deadline->passed(clock_)) {
    running_->cancel->request(StopReason::deadline);
  }
}

void CallQueue::start_locked(const Job& job) {
  running_ = Running{job.connection, job.id_key, job.cancel, std::nullopt};
}

// The job is already the running call (start_locked, under the same lock
// that took it off the queue).
void CallQueue::run_job(Job job) {
  std::function<void()> hook;
  {
    const std::lock_guard lock{mutex_};
    hook = on_start_;
  }
  if (hook) {
    hook();
  }
  job.run();
  {
    // Under the lock, so no cancel or deadline can raise the flag again
    // between lowering it and forgetting the call: a request that came
    // after the call returned must not interrupt the next command.
    const std::lock_guard lock{mutex_};
    job.cancel->lower_interrupt();
    running_.reset();
  }
  idle_.notify_all();
}

// Takes the oldest queued job and makes it the running call in one step:
// between leaving the queue and running, a call is never invisible to
// pending() and cancel().
std::optional<CallQueue::Job> CallQueue::take_locked() {
  if (queue_.empty()) {
    return std::nullopt;
  }
  Job job = std::move(queue_.front());
  queue_.pop_front();
  start_locked(job);
  return job;
}

bool CallQueue::run_next() {
  std::optional<Job> job;
  {
    const std::lock_guard lock{mutex_};
    if (running_) {
      return false;  // a call is running (re-entered from inside a call)
    }
    job = take_locked();
  }
  if (!job) {
    return false;
  }
  run_job(std::move(*job));
  return true;
}

void CallQueue::worker_loop() {
  for (;;) {
    std::optional<Job> job;
    {
      std::unique_lock lock{mutex_};
      work_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
      if (stopping_) {
        return;
      }
      job = take_locked();
    }
    if (job) {
      run_job(std::move(*job));
    }
  }
}

void CallQueue::watchdog_loop() {
  std::unique_lock lock{mutex_};
  while (!stopping_) {
    if (running_ && running_->deadline) {
      if (running_->deadline->passed(clock_)) {
        running_->cancel->request(StopReason::deadline);
        running_->deadline.reset();
        continue;
      }
      watch_.wait_for(lock, kWatchdogPoll);
    } else {
      watch_.wait(lock);
    }
  }
}

void CallQueue::close_connection(std::uint64_t connection) {
  std::vector<Job> dropped;
  {
    std::unique_lock lock{mutex_};
    for (auto it = queue_.begin(); it != queue_.end();) {
      if (it->connection == connection) {
        dropped.push_back(std::move(*it));
        it = queue_.erase(it);
      } else {
        ++it;
      }
    }
    if (running_ && running_->connection == connection) {
      running_->cancel->request(StopReason::shutdown);
      if (mode_ == Mode::worker) {
        idle_.wait(lock, [&] { return !running_ || running_->connection != connection; });
      }
    }
  }
  for (Job& job : dropped) {
    if (job.on_dropped) {
      job.on_dropped();
    }
  }
}

void CallQueue::shutdown() {
  {
    const std::lock_guard lock{mutex_};
    if (stopping_) {
      return;
    }
    stopping_ = true;
    queue_.clear();
    if (running_) {
      running_->cancel->request(StopReason::shutdown);
    }
  }
  work_.notify_all();
  watch_.notify_all();
  if (worker_.joinable()) {
    worker_.join();
  }
  if (watchdog_.joinable()) {
    watchdog_.join();
  }
}

}  // namespace hefesto::mcp
