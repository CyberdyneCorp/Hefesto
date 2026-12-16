// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The in-process workloads of hefesto-bench-digital (openspec/changes/
// m10-digital-flow design D18, task 15.1). Each reads its generated input
// (bench/digital/generate.py) outside the timed region when the D18 row
// times a parse, runs the operation --repeat times and returns a JSON report
// with the times in seconds (runs, min, median), the item count the
// operation produced and the process's peak resident set.
//
// Owner: PERF.

#pragma once

#include <cstdint>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace hefesto::bench_digital {

struct Options {
  std::string workload;
  std::string input;        // the generated file or folder of the workload
  std::string until;        // watch: stop once this file exists (the driver writes it after the fake exits)
  int repeat = 3;
  int poll_ms = 250;        // watch: the desktop job host's poll period (design D9)
  int max_seconds = 900;    // watch: give up after this long
  std::string json_path;
};

/// Runs `options.workload`; a JSON object with "error" when it cannot.
[[nodiscard]] nlohmann::json run_workload(const Options& options);

/// The run watcher workload (watch.cpp).
[[nodiscard]] nlohmann::json watch_run(const Options& options);

/// The process's peak resident set in bytes.
[[nodiscard]] std::uint64_t peak_rss_bytes();

/// {"runs": [...], "min": x, "median": y}.
[[nodiscard]] nlohmann::json timing(std::vector<double> runs);

}  // namespace hefesto::bench_digital
