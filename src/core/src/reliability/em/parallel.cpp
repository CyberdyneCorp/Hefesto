// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Work by index range on the task executor (design D9, D18; round 3).
//
// Owner: EM.

#include "reliability/em/parallel.hpp"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>

#include "hefesto/platform/task_executor.hpp"

namespace hefesto::reliability {

namespace {

/// Shared by the caller and its helper tasks. A helper that starts after
/// every range was claimed finds nothing to do and never calls the body,
/// which refers to the caller's data.
struct Ranges {
  std::function<void(std::size_t, std::size_t)> body;
  std::size_t n = 0;
  std::size_t chunk = 1;
  std::size_t total = 0;  // ranges
  std::atomic<std::size_t> next{0};
  std::mutex mutex;
  std::condition_variable all_done;
  std::size_t done = 0;

  /// Claims and runs ranges until none is left.
  void work() {
    for (std::size_t r = next.fetch_add(1); r < total; r = next.fetch_add(1)) {
      const std::size_t begin = r * chunk;
      body(begin, std::min(n, begin + chunk));
      const std::lock_guard lock(mutex);
      if (++done == total) {
        all_done.notify_all();
      }
    }
  }
};

}  // namespace

void for_ranges(platform::TaskExecutor* tasks, std::size_t n, std::size_t chunk,
                const std::function<void(std::size_t, std::size_t)>& body) {
  chunk = std::max<std::size_t>(chunk, 1);
  if (tasks == nullptr || n <= chunk) {
    for (std::size_t begin = 0; begin < n; begin += chunk) {
      body(begin, std::min(n, begin + chunk));
    }
    return;
  }
  auto state = std::make_shared<Ranges>();
  state->body = body;
  state->n = n;
  state->chunk = chunk;
  state->total = (n + chunk - 1) / chunk;
  constexpr std::size_t kMaxHelpers = 16;
  const std::size_t helpers = std::min(state->total - 1, kMaxHelpers);
  for (std::size_t h = 0; h < helpers; ++h) {
    tasks->submit([state] { state->work(); });
  }
  state->work();
  std::unique_lock lock(state->mutex);
  state->all_done.wait(lock, [&] { return state->done == state->total; });
}

}  // namespace hefesto::reliability
