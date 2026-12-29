// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Work by index range on the task executor (design D9, D18; round 3, task
// 8.7): the EM items' metrics are computed in ranges by whichever thread
// claims them, the caller included, so that a run already on the executor
// (a background `emcheck`) never waits for a task queued behind itself.
// Internal to the reliability area.
//
// Owner: EM.

#pragma once

#include <cstddef>
#include <functional>

namespace hefesto::platform {
class TaskExecutor;
}

namespace hefesto::reliability {

/// Calls `body(begin, end)` for consecutive ranges of at most `chunk`
/// indices covering [0, n), each range exactly once; returns when every
/// call returned. Ranges run on `tasks` and on the calling thread; nullptr
/// or n <= chunk: all on the calling thread, in order. `body` must not
/// throw and must write only to its own indices.
void for_ranges(platform::TaskExecutor* tasks, std::size_t n, std::size_t chunk,
                const std::function<void(std::size_t, std::size_t)>& body);

}  // namespace hefesto::reliability
