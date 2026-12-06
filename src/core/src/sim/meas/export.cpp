// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// "Result export": points.csv, statistics.csv and the JSON object.
// Owner: SIMMEAS (M9 R10, task 15.4). See export.hpp.

#include "hefesto/sim/meas/export.hpp"

#include <cmath>
#include <utility>

#include <nlohmann/json.hpp>

namespace hefesto::sim {

namespace {

std::string cell(const std::optional<double>& v) {
  return v ? format_g17(*v) : std::string{};
}

std::string join(const std::vector<std::string>& cells) {
  std::string line;
  for (std::size_t i = 0; i < cells.size(); ++i) {
    line += (i == 0 ? "" : ",") + csv_field(cells[i]);
  }
  return line + "\n";
}

nlohmann::json number(const std::optional<double>& v) {
  if (!v) {
    return nullptr;
  }
  if (std::isinf(*v)) {
    return *v > 0 ? "inf" : "-inf";
  }
  return *v;
}

std::vector<std::string> stats_cells(const StatisticsRow& r) {
  const Descriptive& d = r.stats;
  return {r.group,
          r.measurement,
          std::to_string(d.n),
          std::to_string(d.excluded),
          cell(d.mean),
          cell(d.stddev),
          cell(d.min),
          cell(d.p25),
          cell(d.median),
          cell(d.p75),
          cell(d.max),
          cell(r.capability.lsl),
          cell(r.capability.usl),
          cell(r.capability.cp),
          cell(r.capability.cpk),
          cell(r.yield.yield),
          cell(r.yield.lo),
          cell(r.yield.hi)};
}

constexpr const char* kStatsHeader[] = {"group", "measurement", "n",  "excluded", "mean", "std",
                                        "min",   "p25",         "median", "p75",  "max",  "lsl",
                                        "usl",   "cp",          "cpk",  "yield",  "yield_lo", "yield_hi"};

nlohmann::json point_json(const PointsTable& points, const PointRow& r) {
  nlohmann::json p{{"index", r.index}, {"job", r.job}, {"state", r.state}, {"verdict", r.pass ? "pass" : "fail"}};
  for (std::size_t i = 0; i < r.dimensions.size() && i < points.dimensions.size(); ++i) {
    p["dimensions"][points.dimensions[i]] = r.dimensions[i];
  }
  for (std::size_t i = 0; i < r.measurements.size() && i < points.measurements.size(); ++i) {
    p["measurements"][points.measurements[i]] = number(r.measurements[i].value);
  }
  for (std::size_t i = 0; i < r.specs.size() && i < points.specs.size(); ++i) {
    p["specs"][points.specs[i]] = std::string{spec_result_name(r.specs[i])};
  }
  return p;
}

nlohmann::json statistics_json(const StatisticsRow& r) {
  nlohmann::json s = nlohmann::json::object();
  s["group"] = r.group;
  s["measurement"] = r.measurement;
  s["n"] = r.stats.n;
  s["excluded"] = r.stats.excluded;
  const std::vector<std::optional<double>> values{r.stats.mean, r.stats.stddev, r.stats.min,      r.stats.p25,
                                                  r.stats.median, r.stats.p75, r.stats.max,      r.capability.lsl,
                                                  r.capability.usl, r.capability.cp, r.capability.cpk, r.yield.yield,
                                                  r.yield.lo,     r.yield.hi};
  for (std::size_t i = 0; i < values.size(); ++i) {
    s[kStatsHeader[i + 4]] = number(values[i]);
  }
  return s;
}

StatisticsRow statistics_row(const std::string& group, const std::vector<std::size_t>& points,
                             const std::string& measurement, std::size_t m,
                             const std::vector<std::vector<MeasValue>>& values, const std::optional<Limit>& limit) {
  std::vector<std::optional<double>> column;
  std::size_t passes = 0;
  for (const std::size_t p : points) {
    const std::optional<double> v = p < values.size() && m < values[p].size() ? values[p][m].value : std::nullopt;
    column.push_back(v);
    passes += limit && check_limit(*limit, v) == SpecResult::pass ? 1U : 0U;
  }
  StatisticsRow row{group, measurement, describe(column), {}, {}};
  if (limit) {
    row.capability = capability(column, *limit);
    row.yield = wilson_yield(passes, column.size());
  }
  return row;
}

}  // namespace

std::string csv_field(const std::string& text) {
  if (text.find_first_of(",\"\r\n") == std::string::npos) {
    return text;
  }
  std::string out = "\"";
  for (const char c : text) {
    out += c == '"' ? std::string{"\"\""} : std::string{c};
  }
  return out + "\"";
}

std::string points_table_csv(const PointsTable& table) {
  std::vector<std::string> header{"index", "job", "state"};
  header.insert(header.end(), table.dimensions.begin(), table.dimensions.end());
  header.insert(header.end(), table.measurements.begin(), table.measurements.end());
  for (const std::string& s : table.specs) {
    header.push_back(s + ":result");
  }
  header.emplace_back("verdict");
  std::string out = join(header);
  for (const PointRow& r : table.rows) {
    std::vector<std::string> cells{std::to_string(r.index), r.job, r.state};
    cells.insert(cells.end(), r.dimensions.begin(), r.dimensions.end());
    for (const MeasValue& v : r.measurements) {
      cells.push_back(cell(v.value));
    }
    for (const SpecResult s : r.specs) {
      cells.emplace_back(spec_result_name(s));
    }
    cells.emplace_back(r.pass ? "pass" : "fail");
    out += join(cells);
  }
  return out;
}

std::string statistics_csv(const std::vector<StatisticsRow>& rows) {
  std::string out = join(std::vector<std::string>(std::begin(kStatsHeader), std::end(kStatsHeader)));
  for (const StatisticsRow& r : rows) {
    out += join(stats_cells(r));
  }
  return out;
}

std::string results_json(const std::string& runset_json, const PointsTable& points,
                         const std::vector<StatisticsRow>& statistics) {
  nlohmann::json j;
  j["runSet"] = runset_json.empty() ? nlohmann::json(nullptr) : nlohmann::json::parse(runset_json, nullptr, false);
  nlohmann::json rows = nlohmann::json::array();
  for (const PointRow& r : points.rows) {
    rows.push_back(point_json(points, r));
  }
  j["points"] = std::move(rows);
  nlohmann::json stats = nlohmann::json::array();
  for (const StatisticsRow& r : statistics) {
    stats.push_back(statistics_json(r));
  }
  j["statistics"] = std::move(stats);
  return j.dump(2) + "\n";
}

std::vector<StatisticsRow> statistics_rows(const std::vector<std::pair<std::string, std::vector<std::size_t>>>& groups,
                                           const std::vector<std::string>& measurements,
                                           const std::vector<std::vector<MeasValue>>& values,
                                           const std::vector<std::optional<Limit>>& limits) {
  std::vector<StatisticsRow> out;
  for (const auto& [group, points] : groups) {
    for (std::size_t m = 0; m < measurements.size(); ++m) {
      const std::optional<Limit> limit = m < limits.size() ? limits[m] : std::nullopt;
      out.push_back(statistics_row(group, points, measurements[m], m, values, limit));
    }
  }
  return out;
}

}  // namespace hefesto::sim
