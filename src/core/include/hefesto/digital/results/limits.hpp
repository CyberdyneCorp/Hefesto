// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Input limits of run results (capability digital-flow-results "Results
// input limits"; Q-DIGITAL-18; design D15). Every limit holds in both
// magic-compat modes; at a limit the reader stops with DIGITAL-RESULT-018
// naming the limit and the value, keeps what it read before marked
// truncated, and the rest of the run is still shown. The limits not in the
// spec's table (netgen JSON of a run, warning/error line sets) are new
// crafted-input limits approved with their recommended value
// (Q-DIGITAL-78). Defined here, not in digital/limits.hpp (SCAFFOLD's).
//
// Owner: RESULTS.

#pragma once

#include <cstddef>
#include <cstdint>

#include "hefesto/digital/limits.hpp"

namespace hefesto::digital::results {

struct ResultLimits {
  // Run JSON files (Q-DIGITAL-18).
  std::uint64_t run_json_bytes = 64 * kMiB;  // resolved.json, state_out.json, hefesto-run.json, digital.json
  std::size_t run_json_depth = 64;
  std::uint64_t metrics_bytes = 64 * kMiB;  // final/metrics.json
  std::size_t metrics = 1'000'000;
  std::size_t step_dirs = 10'000;  // step directories per run
  // Reports (spec "Results input limits").
  std::uint64_t magic_drc_bytes = 1 * kGiB;
  std::size_t magic_drc_boxes = 20'000'000;
  std::uint64_t openroad_drc_bytes = 1 * kGiB;
  std::size_t openroad_drc_records = 10'000'000;
  std::uint64_t antenna_bytes = 256 * kMiB;
  std::size_t antenna_violations = 1'000'000;
  // KLayout report databases: the tapeout-signoff-checklist reader's limits.
  std::uint64_t lyrdb_bytes = 512 * kMiB;
  std::size_t lyrdb_items = 2'000'000;
  std::size_t lyrdb_categories = 100'000;
  std::size_t lyrdb_depth = 64;
  // Q-DIGITAL-78 (new crafted-input limits, recommended values).
  std::uint64_t netgen_json_bytes = 256 * kMiB;  // lvs.netgen.json of a run
  std::size_t netgen_json_depth = 64;
  std::uint64_t log_set_bytes = 64 * kMiB;  // warning.log / error.log read as line sets
  // Q-DIGITAL-85 (new crafted-input limit, recommended value).
  std::size_t gates = 10'000;  // entries of the digital.json `gates` array
  // Log viewer (design D10): whole files up to 64 MiB, paged above.
  std::uint64_t log_paged_threshold = 64 * kMiB;
  std::size_t log_index_stride = 4'096;  // one 8-byte offset every 4,096 lines

  friend bool operator==(const ResultLimits&, const ResultLimits&) = default;
};

}  // namespace hefesto::digital::results
