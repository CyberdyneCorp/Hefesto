// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The metrics model and the gates (capability digital-flow-results
// "Metrics model", "Metric evaluation"; design D10; Q-DIGITAL-18). Metric
// names are split at each `__` into `<category>__<name>[__<modifier>]*`; a
// `<key>:<value>` modifier is a dimension. Values keep their source text
// (shown without rounding) and are parsed to a double for gates and
// comparisons. Names that do not follow the pattern go to category
// `other`. Gates use the aggregate value (no dimensions); a missing or
// non-numeric metric is "not available", never pass.
//
// Owner: RESULTS.

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/digital/results/limits.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::digital::results {

struct MetricName {
  std::string full;
  std::string category;                                         // "other" when the pattern does not hold
  std::string base;                                             // name parts joined with "__" ("setup__ws")
  std::vector<std::pair<std::string, std::string>> dimensions;  // key:value modifiers in order
  bool other = false;

  friend bool operator==(const MetricName&, const MetricName&) = default;
};

[[nodiscard]] MetricName parse_metric_name(std::string_view full);

enum class MetricKind : std::uint8_t { number, string, boolean, null, other };

struct Metric {
  std::string name;
  MetricKind kind = MetricKind::null;
  std::string text;              // source text (strings decoded, without quotes)
  std::optional<double> number;  // finite numbers only

  friend bool operator==(const Metric&, const Metric&) = default;
};

struct Metrics {
  std::vector<Metric> items;  // file order
  bool truncated = false;
  std::vector<diag::Diagnostic> diagnostics;  // DIGITAL-RESULT-001 / -018

  [[nodiscard]] const Metric* find(std::string_view name) const noexcept;
};

/// A name index over a Metrics, built once (gate evaluation and comparisons
/// look up many names; Metrics::find is a linear scan). The Metrics must
/// outlive the index and not change while it is used.
class MetricIndex {
 public:
  explicit MetricIndex(const Metrics& metrics);
  [[nodiscard]] const Metric* find(std::string_view name) const;

 private:
  struct Hash {
    using is_transparent = void;
    std::size_t operator()(std::string_view s) const noexcept { return std::hash<std::string_view>{}(s); }
  };
  std::unordered_map<std::string_view, const Metric*, Hash, std::equal_to<>> index_;
};

/// final/metrics.json (a JSON object of metrics).
[[nodiscard]] Metrics read_metrics_json(std::string_view text, const ResultLimits& limits = {});
/// The `metrics` object of a step's state_out.json.
[[nodiscard]] Metrics read_state_metrics(std::string_view state_out, const ResultLimits& limits = {});

/// One row of the metrics browser: a base name with its aggregate value
/// and one column per dimension value.
struct MetricRow {
  std::string base;
  std::optional<std::string> aggregate;                      // value without dimensions
  std::vector<std::pair<std::string, std::string>> columns;  // dimension value(s) -> value text

  friend bool operator==(const MetricRow&, const MetricRow&) = default;
};

struct MetricGroup {
  std::string category;
  std::vector<MetricRow> rows;  // order of first appearance

  friend bool operator==(const MetricGroup&, const MetricGroup&) = default;
};

/// The browser groups: categories in order of first appearance, `other` last.
[[nodiscard]] std::vector<MetricGroup> group_metrics(const Metrics& metrics);

/// One point of a metric's per-step history.
struct HistoryPoint {
  std::size_t ordinal = 0;
  std::string step;  // step directory name
  std::string text;

  friend bool operator==(const HistoryPoint&, const HistoryPoint&) = default;
};

// --- gates ---------------------------------------------------------------------

enum class GateOp : std::uint8_t { greater, less };  // fails when value > / < threshold

struct Gate {
  std::string metric;
  GateOp op = GateOp::greater;
  double threshold = 0.0;
  std::string threshold_text = "0";

  friend bool operator==(const Gate&, const Gate&) = default;
};

struct GateSet {
  std::vector<Gate> gates;
  bool from_design = false;  // read from <design dir>/.hefesto/digital.json
  std::vector<diag::Diagnostic> warnings;
};

/// The spec's default gate table, in its order.
[[nodiscard]] GateSet default_gates();

/// The `gates` member of digital.json (Q-DIGITAL-79): an array of
/// {"metric", "fails_when" (">" or "<"), "threshold" (number)} replacing the
/// default set. A malformed file or entry falls back (whole file) or is
/// skipped (entry, of any JSON kind) with a DIGITAL-RESULT-001 warning; no
/// `gates` member gives the default set. More than `limits.gates` entries
/// keeps the first ones with a DIGITAL-RESULT-018 warning (Q-DIGITAL-85).
[[nodiscard]] GateSet parse_design_gates(std::string_view digital_json, const ResultLimits& limits = {});
/// Reads `<design dir>/.hefesto/digital.json`; a missing file gives the
/// default set without a warning, an unreadable one with a warning.
[[nodiscard]] GateSet read_design_gates(platform::FileSystem& files, const platform::Path& design_dir,
                                        const ResultLimits& limits = {});

enum class GateState : std::uint8_t { pass, fail, not_available };

[[nodiscard]] std::string_view gate_state_name(GateState state) noexcept;

struct GateRow {
  Gate gate;
  GateState state = GateState::not_available;
  std::string value;  // source text, empty when not available

  friend bool operator==(const GateRow&, const GateRow&) = default;
};

struct GateTable {
  std::vector<GateRow> rows;
  [[nodiscard]] std::size_t count(GateState state) const noexcept;
};

[[nodiscard]] GateTable evaluate_gates(const Metrics& metrics, const GateSet& gates);

/// Preferred direction for comparisons: -1 lower is better, +1 higher is
/// better, 0 none (spec "Metric evaluation").
[[nodiscard]] int metric_direction(std::string_view name);

}  // namespace hefesto::digital::results
