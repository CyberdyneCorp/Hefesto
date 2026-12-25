// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The run-set, corner, Monte Carlo and yield views (see runset_view.hpp).
//
// Owner: SHELL (M9 R11, VIEWS).

#include "hefesto/shell/runset_view.hpp"

#include <algorithm>
#include <cstdio>
#include <utility>

#include "hefesto/sim/cmd/testbench_state.hpp"
#include "hefesto/sim/deck/spice_text.hpp"
#include "hefesto/sim/meas/stats.hpp"
#include "hefesto/sim/runset/verdict.hpp"

namespace hefesto::shell {

namespace {

constexpr std::string_view kNone = "–";

std::string state_name(sim::JobState s) {
  switch (s) {
    case sim::JobState::queued: return "queued";
    case sim::JobState::preparing: return "preparing";
    case sim::JobState::loading: return "loading";
    case sim::JobState::running: return "running";
    case sim::JobState::paused: return "paused";
    case sim::JobState::completed: return "completed";
    case sim::JobState::failed: return "failed";
    case sim::JobState::cancelled: return "cancelled";
  }
  return "queued";
}

// The point state with its shape (shapes do not rely on colour alone).
std::string state_text(std::string_view state) {
  if (state == "completed") return "● done";
  if (state == "running" || state == "loading" || state == "preparing" || state == "paused") {
    return "▲ " + std::string{state};
  }
  if (state == "failed") return "■ failed";
  return "◆ " + std::string{state};
}

std::string value_text(const std::optional<double>& v) {
  return v ? sim::format_si(*v) : std::string{kNone};
}

std::string percent(double fraction) {
  char buffer[32];
  std::snprintf(buffer, sizeof buffer, "%.1f %%", fraction * 100.0);
  return buffer;
}

const sim::RunSet* find_run_set(const sim::Session& session, std::string_view id) {
  if (session.run_sets.empty()) return nullptr;
  if (id.empty()) return &session.run_sets.back();
  const auto it = std::find_if(session.run_sets.begin(), session.run_sets.end(),
                               [&](const sim::RunSet& r) { return r.spec.id == id; });
  return it == session.run_sets.end() ? nullptr : &*it;
}

// The definitions of the run set's testbench, else the current one's (as `sim stats`).
const sim::TestbenchExtras& extras_for(const sim::Session& session, const sim::RunSet& rs) {
  static const sim::TestbenchExtras kEmpty;
  for (const sim::Testbench& tb : session.testbenches) {
    if (tb.name == rs.context.testbench) return sim::extras_of(tb);
  }
  for (const sim::Testbench& tb : session.testbenches) {
    if (sim::extras_of(tb).current) return sim::extras_of(tb);
  }
  return kEmpty;
}

bool has_dimension(const sim::RunSet& rs, sim::Dimension::Kind kind) {
  return std::any_of(rs.dimensions.begin(), rs.dimensions.end(),
                     [kind](const sim::Dimension& d) { return d.kind == kind; });
}

std::string point_label(const sim::PointRow& row) {
  std::string label;
  for (const std::string& d : row.dimensions) label += (label.empty() ? "" : " · ") + d;
  return label.empty() ? "p" + std::to_string(row.index) : label;
}

std::string spec_text(const sim::PointRow& row, bool has_specs) {
  if (!has_specs || row.state != "completed") return std::string{kNone};
  return row.pass ? "● pass" : "■ fail";
}

void fill_points(RunSetView& view, const sim::RunSetEvaluation& e, bool has_specs) {
  view.columns = {"Point", "State"};
  for (const std::string& m : e.points.measurements) view.columns.push_back(m);
  view.columns.emplace_back("Spec");
  for (const sim::PointRow& row : e.points.rows) {
    RunSetPointRow out{point_label(row), state_text(row.state), {}, spec_text(row, has_specs)};
    for (const sim::MeasValue& v : row.measurements) out.values.push_back(value_text(v.value));
    view.rows.push_back(std::move(out));
  }
}

void fill_corners(RunSetView& view, const sim::CornerMatrix& matrix) {
  view.corner_columns = {"Corner", "Verdict"};
  for (const std::string& c : matrix.columns) view.corner_columns.push_back(c);
  for (const sim::MatrixRow& row : matrix.rows) {
    CornerStateRow out{row.corner, std::string{sim::verdict_name(row.verdict)}, {}};
    for (const sim::MatrixCell& cell : row.cells) {
      out.cells.push_back(std::string{sim::mark_symbol(cell.mark)} + " " + value_text(cell.value));
    }
    view.corners.push_back(std::move(out));
  }
}

std::vector<double> limit_values(const sim::Limit& limit) {
  switch (limit.kind) {
    case sim::Limit::Kind::min:
    case sim::Limit::Kind::max: return {limit.a};
    case sim::Limit::Kind::range: return {limit.a, limit.b};
    case sim::Limit::Kind::target: return {limit.a - limit.b, limit.a + limit.b};
  }
  return {};
}

// The measurement the histogram shows: the first with a specification, else the first.
std::size_t histogram_measurement(const std::vector<sim::Measurement>& ms, const std::vector<sim::CornerSpec>& specs) {
  for (std::size_t i = 0; i < ms.size(); ++i) {
    for (const sim::CornerSpec& s : specs) {
      if (sim::ascii_lower(s.measurement) == sim::ascii_lower(ms[i].name)) return i;
    }
  }
  return 0;
}

std::optional<HistogramView> histogram_view(const sim::RunSetEvaluation& e, const std::vector<sim::Measurement>& ms,
                                            const std::vector<sim::CornerSpec>& specs) {
  if (ms.empty()) return std::nullopt;
  const std::size_t m = histogram_measurement(ms, specs);
  std::vector<std::optional<double>> values;
  for (std::size_t i = 0; i < e.values.size(); ++i) {
    if (i < e.counted.size() && e.counted[i]) values.push_back(e.values[i][m].value);
  }
  const auto h = sim::histogram(values);
  if (!h.ok() || h.value().counts.empty()) return std::nullopt;
  HistogramView out{ms[m].name, {}, {}, {}};
  for (std::size_t b = 0; b < h.value().counts.size(); ++b) {
    const double lo = h.value().min + h.value().width * static_cast<double>(b);
    out.bars.push_back(HistogramBar{lo, lo + h.value().width, h.value().counts[b]});
  }
  for (const sim::CornerSpec& s : specs) {
    if (sim::ascii_lower(s.measurement) == sim::ascii_lower(ms[m].name)) out.limits = limit_values(s.limit);
  }
  const sim::Descriptive d = sim::describe(values);
  out.summary = "n = " + std::to_string(d.n) + " · mean " + value_text(d.mean) + " · σ " + value_text(d.stddev);
  return out;
}

std::string yield_text(const sim::YieldInterval& y) {
  return y.yield ? percent(*y.yield) : std::string{kNone};
}

// The counted points that pass `pass(i)`.
template <typename Pass>
std::size_t count_counted(const sim::RunSetEvaluation& e, Pass pass) {
  std::size_t n = 0;
  for (std::size_t i = 0; i < e.counted.size(); ++i) {
    if (e.counted[i] && pass(i)) ++n;
  }
  return n;
}

void fill_specs(RunSetView& view, const sim::RunSetEvaluation& e, const std::vector<sim::CornerSpec>& specs) {
  const std::size_t counted = count_counted(e, [](std::size_t) { return true; });
  const std::size_t passed =
      count_counted(e, [&e](std::size_t i) { return i < e.points.rows.size() && e.points.rows[i].pass; });
  for (std::size_t s = 0; s < specs.size(); ++s) {
    const std::size_t k = count_counted(e, [&e, s](std::size_t i) {
      return s < e.outcomes[i].size() && e.outcomes[i][s].result == sim::SpecResult::pass;
    });
    view.specs.push_back(SpecYieldRow{specs[s].measurement, limit_text(specs[s].limit),
                                      std::to_string(k) + " / " + std::to_string(counted),
                                      yield_text(sim::wilson_yield(k, counted))});
  }
  if (specs.empty()) return;
  view.yield_line = "yield " + yield_text(sim::run_set_yield(e)) + " (" + std::to_string(passed) + " / " +
                    std::to_string(counted) + ") · " + specs.front().measurement + " " + limit_text(specs.front().limit);
}

// A point without vectors in the job manager: its stored raw file, if any.
void add_stored(const sim::Session& session, const sim::JobId& job, sim::PointData& d) {
  const sim::ResultStore& store = session.results;
  if (!sim::is_safe_job_id(job) || store.files == nullptr) return;
  const platform::Path path = store.root / job / "result.raw";
  if (!store.files->exists(path)) return;
  auto plot = store.read_raw(path);
  if (!plot.ok()) return;
  d.vectors = std::move(plot.value().vectors);
  if (session.jobs.record(job) == nullptr) {
    d.state = "completed";
    d.completed = true;
  }
}

}  // namespace

std::string limit_text(const sim::Limit& limit) {
  switch (limit.kind) {
    case sim::Limit::Kind::max: return "< " + sim::format_si(limit.a);
    case sim::Limit::Kind::min: return "> " + sim::format_si(limit.a);
    case sim::Limit::Kind::range: return sim::format_si(limit.a) + " .. " + sim::format_si(limit.b);
    case sim::Limit::Kind::target: return sim::format_si(limit.a) + " ± " + sim::format_si(limit.b);
  }
  return {};
}

sim::PointSource session_point_source(const sim::Session& session) {
  return [&session](std::size_t, const sim::JobId& job) {
    sim::PointData d;
    if (const sim::JobRecord* rec = session.jobs.record(job)) {
      d.state = state_name(rec->job.state);
      d.completed = rec->job.state == sim::JobState::completed;
      for (const sim::LogLine& l : rec->log) d.log.push_back(l.text);
      if (!sim::result_vectors(*rec).empty()) {
        d.vectors = sim::result_vectors(*rec);
        return d;
      }
    }
    add_stored(session, job, d);
    return d;
  };
}

RunSetView runset_view(const sim::Session& session, std::string_view id) {
  return runset_view(session, id, session_point_source(session));
}

RunSetView runset_view(const sim::Session& session, std::string_view id, const sim::PointSource& source) {
  RunSetView view;
  const sim::RunSet* rs = find_run_set(session, id);
  if (rs == nullptr) {
    view.notice = id.empty() ? "No run set: sim runset run, sim corners run or sim mc run" : "No run set " + std::string{id};
    return view;
  }
  view.run_set = rs->spec.id;
  view.testbench = rs->context.testbench;
  const sim::TestbenchExtras& e = extras_for(session, *rs);
  const sim::RunSetEvaluation ev = sim::evaluate_run_set(*rs, e.measurements, e.specs, source);
  fill_points(view, ev, !e.specs.empty());
  if (has_dimension(*rs, sim::Dimension::Kind::corner)) {
    fill_corners(view, sim::run_set_matrix(*rs, ev, e.measurements, e.specs));
  }
  if (has_dimension(*rs, sim::Dimension::Kind::monte_carlo)) view.histogram = histogram_view(ev, e.measurements, e.specs);
  fill_specs(view, ev, e.specs);
  if (e.measurements.empty()) view.notice = "No measurements: sim meas add <name> ... (then sim spec add)";
  return view;
}

}  // namespace hefesto::shell
