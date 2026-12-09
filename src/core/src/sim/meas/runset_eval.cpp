// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Measurements, specifications, statistics and the corner matrix over a run
// set. Owner: SIMMEAS (M9 R10, task 15.4). See runset_eval.hpp.

#include "hefesto/sim/meas/runset_eval.hpp"

#include <algorithm>

#include "hefesto/sim/deck/spice_text.hpp"

namespace hefesto::sim {

namespace {

std::optional<std::size_t> corner_dimension_of(const RunSet& rs) {
  for (std::size_t d = 0; d < rs.dimensions.size(); ++d) {
    if (rs.dimensions[d].kind == Dimension::Kind::corner) {
      return d;
    }
  }
  return std::nullopt;
}

std::string corner_of(const RunSet& rs, std::size_t index) {
  const RunPoint& p = rs.points[index];
  return p.corner.empty() ? rs.context.corner : p.corner;
}

std::vector<std::string> corner_names(const RunSet& rs) {
  const auto d = corner_dimension_of(rs);
  if (!d) {
    return {rs.context.corner};
  }
  std::vector<std::string> names;
  for (const CornerLevel& c : rs.dimensions[*d].corners) {
    names.push_back(c.name);
  }
  return names;
}

std::size_t corner_level(const RunSet& rs, std::size_t index) {
  const auto d = corner_dimension_of(rs);
  const RunPoint& p = rs.points[index];
  return d && *d < p.levels.size() ? p.levels[*d] : 0;
}

void add_sweep_values(const Dimension& dim, std::size_t level, DimensionValues& out) {
  for (std::size_t v = 0; v < dim.variables.size() && level < dim.values.size() && v < dim.values[level].size(); ++v) {
    const SweepVariableRef& ref = dim.variables[v];
    const std::string name = ref.kind == SweepVariableRef::Kind::temperature ? "temp"
                             : ref.kind == SweepVariableRef::Kind::supply    ? "supply"
                                                                             : ascii_lower(ref.name);
    out[name] = dim.values[level][v];
  }
}

// The measurement values of one point; `stale` for a measurement whose
// vectors were not kept.
std::vector<MeasValue> point_values(const RunSet& rs, std::size_t i, const PointData& data,
                                    const std::vector<Measurement>& measurements,
                                    std::vector<diag::Diagnostic>& warnings) {
  if (!data.completed) {
    return std::vector<MeasValue>(measurements.size(), MeasValue{std::nullopt, "job " + data.state});
  }
  if (!data.vectors) {
    return std::vector<MeasValue>(measurements.size(), MeasValue{std::nullopt, "stale"});
  }
  return evaluate_point(measurements, plots_of(*data.vectors), point_dimension_values(rs, i), data.log, &warnings);
}

std::vector<SpecOutcome> point_outcomes(const std::string& corner, const std::vector<MeasValue>& values,
                                        const std::vector<Measurement>& measurements,
                                        const std::vector<CornerSpec>& specs, bool& pass) {
  std::vector<SpecOutcome> out;
  pass = true;
  for (const CornerSpec& spec : specs) {
    const auto limit = limit_at(spec, corner);
    const auto it = std::find_if(measurements.begin(), measurements.end(), [&](const Measurement& m) {
      return ascii_lower(m.name) == ascii_lower(spec.measurement);
    });
    if (!limit) {
      out.push_back(SpecOutcome{SpecResult::pass, std::nullopt, "not applicable"});
      continue;
    }
    const MeasValue v = it == measurements.end() ? MeasValue{std::nullopt, "no measurement " + spec.measurement}
                                                 : values[static_cast<std::size_t>(it - measurements.begin())];
    out.push_back(evaluate_spec(*limit, v));
    pass = pass && out.back().result == SpecResult::pass;
  }
  return out;
}

bool is_counted(const RunSet& rs, std::size_t i, const PointData& data) {
  const RunPoint& p = rs.points[i];
  if (p.nominal) {
    return false;  // shown separately
  }
  const bool exclude_failed = rs.context.monte_carlo && rs.context.monte_carlo->exclude_failed && p.monte_carlo;
  return !(exclude_failed && !data.completed);
}

void make_groups(const RunSet& rs, RunSetEvaluation& e) {
  std::vector<std::size_t> all;
  for (std::size_t i = 0; i < rs.points.size(); ++i) {
    if (e.counted[i]) {
      all.push_back(i);
    }
  }
  const auto d = corner_dimension_of(rs);
  if (d && rs.dimensions.size() > 1) {
    const std::vector<std::string> names = corner_names(rs);
    for (std::size_t level = 0; level < names.size(); ++level) {
      std::vector<std::size_t> members;
      for (const std::size_t i : all) {
        if (corner_level(rs, i) == level) {
          members.push_back(i);
        }
      }
      e.groups.emplace_back(names[level], std::move(members));
    }
  }
  e.groups.emplace_back("all", std::move(all));
}

}  // namespace

DimensionValues point_dimension_values(const RunSet& rs, std::size_t index) {
  DimensionValues out;
  if (index >= rs.points.size()) {
    return out;
  }
  const RunPoint& p = rs.points[index];
  for (std::size_t d = 0; d < rs.dimensions.size() && d < p.levels.size(); ++d) {
    const Dimension& dim = rs.dimensions[d];
    const std::size_t level = p.levels[d];
    if (dim.kind == Dimension::Kind::corner && level < dim.corners.size()) {
      out["temp"] = dim.corners[level].temperature;
      out["supply"] = dim.corners[level].supply;
    } else if (dim.kind == Dimension::Kind::monte_carlo) {
      out["mc"] = static_cast<double>(p.sample);
    } else {
      add_sweep_values(dim, level, out);
    }
  }
  return out;
}

std::vector<std::string> dimension_names(const std::vector<SweepDefinition>& sweeps) {
  std::vector<std::string> names{"temp", "supply", "mc"};
  for (const SweepDefinition& s : sweeps) {
    if (auto ref = parse_sweep_variable(s.variable); ref.ok() && !ref.value().name.empty()) {
      names.push_back(ascii_lower(ref.value().name));
    }
  }
  return names;
}

RunSetEvaluation evaluate_run_set(const RunSet& rs, const std::vector<Measurement>& measurements,
                                  const std::vector<CornerSpec>& specs, const PointSource& source) {
  RunSetEvaluation e;
  for (const Dimension& d : rs.dimensions) {
    e.points.dimensions.push_back(d.name);
  }
  for (const Measurement& m : measurements) {
    e.points.measurements.push_back(m.name);
  }
  for (const CornerSpec& s : specs) {
    e.points.specs.push_back(s.measurement);
  }
  for (std::size_t i = 0; i < rs.points.size(); ++i) {
    const JobId job = i < rs.records.size() ? rs.records[i].job : point_job_id(rs.spec.id, i);
    const PointData data = source(i, job);
    PointRow row;
    row.index = i;
    row.job = job;
    row.state = data.state;
    for (std::size_t d = 0; d < rs.dimensions.size() && d < rs.points[i].levels.size(); ++d) {
      row.dimensions.push_back(rs.dimensions[d].label(rs.points[i].levels[d]));
    }
    row.measurements = point_values(rs, i, data, measurements, e.warnings);
    bool pass = true;
    std::vector<SpecOutcome> outcomes = point_outcomes(corner_of(rs, i), row.measurements, measurements, specs, pass);
    for (const SpecOutcome& o : outcomes) {
      row.specs.push_back(o.result);
    }
    row.pass = pass && data.completed;
    e.values.push_back(row.measurements);
    e.outcomes.push_back(std::move(outcomes));
    e.counted.push_back(is_counted(rs, i, data));
    e.points.rows.push_back(std::move(row));
  }
  make_groups(rs, e);
  return e;
}

std::vector<StatisticsRow> run_set_statistics(const RunSetEvaluation& e, const std::vector<Measurement>& measurements,
                                              const std::vector<CornerSpec>& specs) {
  std::vector<std::string> names;
  std::vector<std::optional<Limit>> limits;
  for (const Measurement& m : measurements) {
    names.push_back(m.name);
    const auto it = std::find_if(specs.begin(), specs.end(), [&](const CornerSpec& s) {
      return ascii_lower(s.measurement) == ascii_lower(m.name);
    });
    limits.push_back(it == specs.end() ? std::nullopt : std::optional<Limit>{it->limit});
  }
  return statistics_rows(e.groups, names, e.values, limits);
}

YieldInterval run_set_yield(const RunSetEvaluation& e) {
  std::size_t k = 0;
  std::size_t m = 0;
  for (std::size_t i = 0; i < e.points.rows.size(); ++i) {
    if (e.counted[i]) {
      ++m;
      k += e.points.rows[i].pass ? 1U : 0U;
    }
  }
  return wilson_yield(k, m);
}

CornerMatrix run_set_matrix(const RunSet& rs, const RunSetEvaluation& e, const std::vector<Measurement>& measurements,
                            const std::vector<CornerSpec>& specs, double marginal_threshold) {
  std::vector<CornerPoint> points;
  std::vector<std::string> names;
  for (const Measurement& m : measurements) {
    names.push_back(m.name);
  }
  for (std::size_t i = 0; i < e.points.rows.size(); ++i) {
    CornerPoint p;
    p.corner = corner_level(rs, i);
    p.completed = e.points.rows[i].state == "completed";
    const std::string& state = e.points.rows[i].state;
    p.final = state == "completed" || state == "failed" || state == "cancelled";
    for (std::size_t m = 0; m < names.size(); ++m) {
      p.values.emplace_back(names[m], e.values[i][m].value);
    }
    points.push_back(std::move(p));
  }
  return corner_matrix(corner_names(rs), points, specs, names, marginal_threshold);
}

}  // namespace hefesto::sim
