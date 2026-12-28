// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Shared types of the reliability area (capabilities reliability-em-rules,
// reliability-ir-drop, reliability-em-check, reliability-visualization;
// openspec/changes/m10-reliability design D3, D16, D18): the input limits of
// "Reliability input limits" (Q-RELIABILITY-22, the same in both
// magic-compat modes) and the cancel token every long loop checks.
//
// Owner: SCAFFOLD.

#pragma once

#include <atomic>
#include <cstddef>

namespace hefesto::reliability {

/// The limits of "Reliability input limits" (Q-RELIABILITY-22). Tests may
/// lower them; the defaults are the approved values.
struct Limits {
  std::size_t rule_file_bytes = std::size_t{1} << 20;          // REL-LIMIT-001
  std::size_t rule_count = 4096;                                // REL-LIMIT-001
  std::size_t device_map_bytes = std::size_t{1} << 20;          // REL-LIMIT-002
  std::size_t current_table_bytes = std::size_t{64} << 20;      // REL-LIMIT-003
  std::size_t current_table_rows = 1'000'000;                   // REL-LIMIT-003
  std::size_t setup_file_bytes = std::size_t{1} << 20;          // REL-LIMIT-004
  std::size_t review_file_bytes = std::size_t{16} << 20;        // REL-LIMIT-005
  std::size_t network_nodes = std::size_t{1} << 25;             // REL-LIMIT-006
  std::size_t network_resistors = std::size_t{1} << 25;         // REL-LIMIT-006
  std::size_t dynamic_time_points = 1'000'000;                  // REL-LIMIT-007
  std::size_t run_file_rows = std::size_t{1} << 22;             // REL-LIMIT-008
};

/// A run's cancel flag (design D18); nullptr: the run cannot be cancelled.
struct CancelToken {
  const std::atomic<bool>* flag = nullptr;

  [[nodiscard]] bool requested() const noexcept { return flag != nullptr && flag->load(std::memory_order_relaxed); }
};

}  // namespace hefesto::reliability
