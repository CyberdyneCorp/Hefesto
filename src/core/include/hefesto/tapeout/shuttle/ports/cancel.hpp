// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// tapeout::shuttle::CancelToken: how a shuttle export, and the sign-off run
// it starts through SignoffPort, is cancelled
// (openspec/changes/m13-tapeout-shuttle/design.md D4, D10). The flag belongs
// to the export job; a cancelled export leaves no MANIFEST.sha256.
//
// Owner: SCAFFOLD.

#pragma once

#include <atomic>

namespace hefesto::tapeout::shuttle {

struct CancelToken {
  /// The job's cancel flag; nullptr = the job cannot be cancelled. Not owned.
  const std::atomic<bool>* flag = nullptr;

  /// True when the job should stop now.
  [[nodiscard]] bool requested() const noexcept { return flag != nullptr && flag->load(std::memory_order_relaxed); }
};

}  // namespace hefesto::tapeout::shuttle
