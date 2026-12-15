// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// CallQueue: a call taken off the queue is the running call at once
// (capability agent-mcp-server "Call ordering and concurrency",
// "Cancellation, time limits and progress", "MCP input limits"; design D7).
//
// Regression: run_next() and the worker took a job off the queue, released
// the lock and only then marked it running. In that window pending() said 0,
// a cancel answered `unknown` (the call then ran uncancelled) and the
// per-connection limit let one more request in. The fake-clock replay
// settled on "the stub is parked or nothing is pending", saw 0 there,
// advanced the clock without granting the tick and the call never finished
// (MCP-PROTO-19/23 failing on loaded CI runners). The test holds the call in
// that window through the on_call_start() seam, so the race is deterministic.

#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <chrono>
#include <future>
#include <memory>
#include <thread>

#include "hefesto/mcp/server/call_queue.hpp"

using namespace hefesto;
using namespace hefesto::mcp;

namespace {

constexpr auto kWait = std::chrono::seconds(10);

CallQueue::Job job(std::string id_key, std::shared_ptr<CancelSignal> cancel, std::function<void()> run) {
  CallQueue::Job j;
  j.connection = 1;
  j.id_key = std::move(id_key);
  j.cancel = std::move(cancel);
  j.run = std::move(run);
  return j;
}

}  // namespace

TEST_CASE("A call leaving the queue is the running call at once",
          "[cap:agent-mcp-server][req:Call ordering and concurrency][req:Cancellation, time limits and progress]") {
  const CallQueue::Mode mode = GENERATE(CallQueue::Mode::manual, CallQueue::Mode::worker);
  Limits limits;
  limits.max_pending_per_connection = 1;
  CallQueue queue{mode, steady_clock(), limits};

  std::promise<void> entered;
  std::promise<void> release;
  std::shared_future<void> released = release.get_future().share();
  queue.on_call_start([&entered, released] {
    entered.set_value();
    (void)released.wait_for(kWait);  // the call is held between leaving the queue and running
  });

  auto cancel = std::make_shared<CancelSignal>();
  std::atomic<bool> stopped_when_run{false};
  REQUIRE(queue.push(job("i:1", cancel, [&] { stopped_when_run = cancel->stopped(); })).ok());
  // Catch2 assertions are not thread-safe: the runner thread only records, the test thread checks.
  std::atomic<bool> ran_next{mode == CallQueue::Mode::worker};
  std::thread runner;
  if (mode == CallQueue::Mode::manual) {
    runner = std::thread([&queue, &ran_next] { ran_next = queue.run_next(); });
  }
  REQUIRE(entered.get_future().wait_for(kWait) == std::future_status::ready);

  CHECK(queue.pending(1) == 1);
  CHECK_FALSE(queue.push(job("i:2", std::make_shared<CancelSignal>(), [] {})).ok());  // MCP-LIMIT-006
  CHECK(queue.cancel(1, "i:1") == CallQueue::CancelResult::signalled);

  release.set_value();
  if (runner.joinable()) {
    runner.join();
  }
  queue.shutdown();
  CHECK(ran_next);
  CHECK(stopped_when_run);
  CHECK(queue.pending(1) == 0);
}
