// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Comparing runs (capability digital-flow-results "Comparing runs"; design
// D10; Q-DIGITAL-29). Metrics present in any run, with the values, the
// absolute and relative difference against the baseline (difference ÷
// |baseline| as a percentage, "n/a" when the baseline is 0 or not a
// number) and better/worse by the metric's direction; the top-level
// resolved.json keys added, removed or changed; the LibreLane version, PDK
// commit and standard-cell library. Runs of different designs give
// DIGITAL-RESULT-004; the layout comparison is unavailable until
// hefesto-collaboration-and-diff lands (DIGITAL-RESULT-029, the action
// shown disabled).
//
// Owner: RESULTS.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/digital/results/summary.hpp"

namespace hefesto::digital::results {

enum class Verdict : std::uint8_t { better, worse, same, none };

[[nodiscard]] std::string_view verdict_name(Verdict verdict) noexcept;

/// One run's difference to the baseline.
struct Delta {
  std::string absolute = "n/a";  // "-60"
  std::string relative = "n/a";  // "-5.00 %"
  Verdict verdict = Verdict::none;
  friend bool operator==(const Delta&, const Delta&) = default;
};

struct MetricComparison {
  std::string name;
  std::vector<std::optional<std::string>> values;  // per run, in run order
  std::vector<Delta> deltas;                       // per run (the baseline's is "same"/none)
  friend bool operator==(const MetricComparison&, const MetricComparison&) = default;
};

enum class ChangeKind : std::uint8_t { added, removed, changed };

struct ConfigChange {
  std::string key;
  ChangeKind kind = ChangeKind::changed;
  std::string before;  // baseline value (canonical JSON), empty when added
  std::string after;   // other value, empty when removed
  friend bool operator==(const ConfigChange&, const ConfigChange&) = default;
};

struct EnvironmentChange {
  std::string field;  // "librelane_version", "pdk_commit", "scl"
  std::string before;
  std::string after;
  friend bool operator==(const EnvironmentChange&, const EnvironmentChange&) = default;
};

struct RunComparison {
  std::size_t baseline = 0;
  std::vector<std::string> tags;
  std::vector<MetricComparison> metrics;   // first appearance order over the runs
  std::vector<ConfigChange> config;        // against the first non-baseline run
  std::vector<EnvironmentChange> environment;
  bool layout_diff_available = false;
  std::string layout_diff_notice;
  std::vector<diag::Diagnostic> diagnostics;  // DIGITAL-RESULT-004, -029
};

/// Two runs; `baseline` is the reference.
[[nodiscard]] RunComparison compare_runs(const RunResults& baseline, const RunResults& other);
/// Any number of runs (one metrics column per run); `baseline` indexes `runs`.
[[nodiscard]] RunComparison compare_runs(std::span<const RunResults* const> runs, std::size_t baseline);

/// The comparison as text (`flow compare`).
[[nodiscard]] std::string comparison_text(const RunComparison& comparison);

}  // namespace hefesto::digital::results
