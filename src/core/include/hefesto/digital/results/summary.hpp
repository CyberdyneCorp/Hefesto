// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Reading a run directory (capability digital-flow-results "Run summary",
// "Metrics model", "Untrusted results and platform availability"; capability
// digital-flow-run "Run directory layout"; design D10; Q-DIGITAL-3, -18,
// -27). read_results collects the summary from hefesto-run.json,
// resolved.json, final/metrics.json (or the newest step state_out.json),
// the step directories and the logs; every file is optional and a missing
// or malformed one leaves its fields unknown with a diagnostic, never a
// failure. The LibreLane version comes from hefesto-run.json, else from
// resolved.json `meta.librelane_version` (Q-DIGITAL-77), else it is
// unknown. Browsing only reads files: no process is ever started.
//
// Owner: RESULTS.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/digital/platform.hpp"
#include "hefesto/digital/reports/reports.hpp"
#include "hefesto/digital/results/limits.hpp"
#include "hefesto/digital/results/metrics.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::digital::results {

inline constexpr std::string_view kUnknown = "unknown";

enum class StepStatus : std::uint8_t { started, finished, skipped };

[[nodiscard]] std::string_view step_status_name(StepStatus status) noexcept;

struct StepInfo {
  std::size_t ordinal = 0;
  std::string dir;   // "44-openroad-detailedrouting"
  std::string slug;  // "openroad-detailedrouting"
  StepStatus status = StepStatus::skipped;
  std::optional<std::string> runtime;       // runtime.txt as written ("0:00:01.250")
  std::optional<std::int64_t> runtime_ms;   // parsed h:mm:ss.fff
  bool has_log = false;                     // <slug>.log
  std::vector<std::string> reports;         // file names under reports/

  friend bool operator==(const StepInfo&, const StepInfo&) = default;
};

/// A report file found in a step's reports/ directory.
struct ReportRef {
  reports::ReportKind kind = reports::ReportKind::magic_drc;
  platform::Path path;
  std::string step;  // step directory name
};

struct RunSummary {
  std::string tag;
  std::string label;  // from the design's digital.json, empty when none
  std::string status = std::string{kUnknown};
  std::optional<int> exit_status;
  std::string started = std::string{kUnknown};
  std::string ended = std::string{kUnknown};
  std::string duration = std::string{kUnknown};  // ended - started, else the sum of step runtimes
  std::string design = std::string{kUnknown};
  std::string flow = std::string{kUnknown};
  std::string librelane_version = std::string{kUnknown};
  std::string version_source;  // "hefesto-run.json", "resolved.json" or ""
  std::string pdk = std::string{kUnknown};
  std::string scl = std::string{kUnknown};
  std::string pdk_commit = std::string{kUnknown};
  bool has_record = false;  // hefesto-run.json present and readable
  bool has_final = false;   // final/ present
  std::optional<std::size_t> warning_lines;
  std::optional<std::size_t> error_lines;
};

struct RunResults {
  platform::Path run_dir;
  RunSummary summary;
  Metrics metrics;
  std::string metrics_source;  // "final/metrics.json", "<step>/state_out.json" or ""
  std::vector<StepInfo> steps;  // ordinal order
  std::vector<ReportRef> reports;
  GateTable gates;
  /// resolved.json top-level members as canonical JSON text (key order of the file).
  std::vector<std::pair<std::string, std::string>> config;
  std::vector<diag::Diagnostic> diagnostics;
};

/// Reads `run_dir`. Fails only when `run_dir` is not a listable directory
/// (DIGITAL-RESULT-001). `gates` defaults to default_gates().
[[nodiscard]] diag::Outcome<RunResults> read_results(platform::FileSystem& files, const platform::Path& run_dir,
                                                     const ResultLimits& limits = {},
                                                     const GateSet* gates = nullptr);

/// The per-step history of `metric` over the step state_out.json files, in
/// ordinal order (steps without the metric are left out).
[[nodiscard]] std::vector<HistoryPoint> metric_history(platform::FileSystem& files, const RunResults& run,
                                                       std::string_view metric, const ResultLimits& limits = {});

/// "NN-slug" -> ordinal and slug; nullopt when the name is not a step directory.
[[nodiscard]] std::optional<std::pair<std::size_t, std::string>> parse_step_dir(std::string_view name);

/// "h:mm:ss.fff" (LibreLane's runtime.txt) in milliseconds.
[[nodiscard]] std::optional<std::int64_t> parse_runtime(std::string_view text);

/// Milliseconds as "h:mm:ss.fff".
[[nodiscard]] std::string format_runtime(std::int64_t ms);

/// What the Runs window offers on a platform (digital-flow-results
/// "Untrusted results and platform availability"; Q-DIGITAL-1): browsing,
/// reports, mapping and the final layout everywhere; rerun, delete and
/// block import only on the desktop. None of them starts a process.
struct RunActions {
  bool browse = true;
  bool open_reports = true;
  bool map_to_layout = true;
  bool open_final_layout = true;
  bool rerun = false;
  bool remove = false;
  bool import_block = false;
  friend bool operator==(const RunActions&, const RunActions&) = default;
};

[[nodiscard]] RunActions run_actions(HostPlatform platform) noexcept;

/// The summary and sign-off table as JSON (hefesto-cli --flow-results
/// --json; two-space indentation, keys in a fixed order, one trailing LF).
[[nodiscard]] std::string results_json(const RunResults& run);

/// The summary as text lines (hefesto-cli --flow-results, `flow results`).
[[nodiscard]] std::string results_text(const RunResults& run);

}  // namespace hefesto::digital::results
