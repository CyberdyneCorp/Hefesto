// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The consecutive-error counter of one plugin (capability plugin-api,
// Requirements "Fault handling" and "Fault counter and breadcrumbs";
// Q-PLUGIN-20; openspec/changes/m13-plugins design D15).
//
// One counter per plugin, across all its callbacks (commands, importers,
// exporters, tasks, panel and overlay callbacks, script callbacks; every
// callback goes through bridge::invoke). HF_E_INTERNAL, or a status outside
// the documented set (positive, or below HF_E_LAST), increments it; any other
// status resets it to 0. Reaching kFaultLimit disables the plugin for the
// session (PLUGIN-FAULT-001); enabling it again re-runs init, which resets
// the counter. Nothing is stored. Thread-safe: tasks finish on workers.
//
// Owner: FAULT.

#pragma once

#include <atomic>

#include "hefesto/plugin.h"

namespace hefesto::plugin::fault {

/// Consecutive faulting callbacks that disable a plugin for the session.
inline constexpr int kFaultLimit = 5;

/// HF_E_INTERNAL, or a status outside the documented set.
[[nodiscard]] constexpr bool counts_as_fault(hf_status status) noexcept {
  return status == HF_E_INTERNAL || status > HF_OK || status < HF_E_LAST;
}

class Counter {
 public:
  /// Records one callback's status; true exactly when this one made the
  /// count reach kFaultLimit (the caller then disables the plugin once).
  bool record(hf_status status) noexcept {
    if (!counts_as_fault(status)) {
      count_.store(0, std::memory_order_relaxed);
      return false;
    }
    return count_.fetch_add(1, std::memory_order_relaxed) + 1 == kFaultLimit;
  }
  void reset() noexcept { count_.store(0, std::memory_order_relaxed); }
  [[nodiscard]] int value() const noexcept { return count_.load(std::memory_order_relaxed); }

 private:
  std::atomic<int> count_{0};
};

}  // namespace hefesto::plugin::fault
