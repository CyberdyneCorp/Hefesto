// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Run-set result export (capability simulation-measurements-and-statistics
// "Result export"): the points table, the statistics table and the JSON
// object, separator `,`, LF, UTF-8, numbers `%.17g` (`inf`, `-inf`), empty
// cells for no value, RFC 4180 quoting only where needed. Exporting never
// recomputes a simulation.
//
// Owner: SIMMEAS (M9 R10, task 15.4).

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/sim/meas/meas.hpp"
#include "hefesto/sim/meas/stats.hpp"

namespace hefesto::sim {

/// One point of the points table.
struct PointRow {
  std::size_t index = 0;
  std::string job;
  std::string state;
  std::vector<std::string> dimensions;   // one label per dimension, in dimension order
  std::vector<MeasValue> measurements;   // definition order
  std::vector<SpecResult> specs;         // one per specification
  bool pass = false;                     // the point verdict
};

struct PointsTable {
  std::vector<std::string> dimensions;
  std::vector<std::string> measurements;
  std::vector<std::string> specs;  // the measurement each specification names
  std::vector<PointRow> rows;      // point-index order
};

/// One row of statistics.csv.
struct StatisticsRow {
  std::string group;  // corner name, or `all`
  std::string measurement;
  Descriptive stats;
  Capability capability;
  YieldInterval yield;  // per specification; undefined without one
};

/// `text` quoted per RFC 4180 when it holds `,`, `"` or a line break.
[[nodiscard]] std::string csv_field(const std::string& text);

[[nodiscard]] std::string points_table_csv(const PointsTable& table);
[[nodiscard]] std::string statistics_csv(const std::vector<StatisticsRow>& rows);
/// `{"runSet": <runset_json>, "points": [...], "statistics": [...]}`;
/// `runset_json` is the run set's runset.json text (empty: null).
[[nodiscard]] std::string results_json(const std::string& runset_json, const PointsTable& points,
                                       const std::vector<StatisticsRow>& statistics);

/// The statistics rows of a run set: per group (point indices, in level
/// order; the caller appends `all` last) and measurement, over the counted
/// points; `limits` gives each measurement's specification limit.
[[nodiscard]] std::vector<StatisticsRow> statistics_rows(
    const std::vector<std::pair<std::string, std::vector<std::size_t>>>& groups,
    const std::vector<std::string>& measurements, const std::vector<std::vector<MeasValue>>& values,
    const std::vector<std::optional<Limit>>& limits);

}  // namespace hefesto::sim
