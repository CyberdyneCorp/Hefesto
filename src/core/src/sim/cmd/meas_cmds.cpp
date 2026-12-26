// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `sim meas`, `sim spec` and `sim stats` (simulation-measurements-and-
// statistics "Measurement and statistics command options"; simulation-
// command "Subcommand table"), and the corner matrix with specifications
// (simulation-corners "Corner matrix"). Definitions are stored in
// testbench.json, one undo step per command. Values are computed from each
// job's stored vectors, so no command here runs a simulation.
//
// Owner: SIMMEAS (M9 R10, task 15.4).

#include <algorithm>
#include <string>
#include <utility>

#include "hefesto/sim/cmd/codes.hpp"
#include "hefesto/sim/cmd/commands.hpp"
#include "hefesto/sim/deck/spice_text.hpp"
#include "hefesto/sim/meas/export.hpp"
#include "hefesto/sim/meas/runset_eval.hpp"
#include "hefesto/sim/meas/stats.hpp"
#include "sim/cmd/sim_command.hpp"

namespace hefesto::sim::cmdimpl {

namespace {

constexpr diag::Done kDone{};

bool same(std::string_view a, std::string_view b) {
  return ascii_lower(a) == ascii_lower(b);
}

std::string state_text(JobState s) {
  switch (s) {
    case JobState::queued: return "queued";
    case JobState::preparing: return "preparing";
    case JobState::loading: return "loading";
    case JobState::running: return "running";
    case JobState::paused: return "paused";
    case JobState::completed: return "completed";
    case JobState::failed: return "failed";
    case JobState::cancelled: return "cancelled";
  }
  return "queued";
}

// What a point's job left: the job manager's record, else the stored raw
// file; without either, its waveforms were not kept.
PointData job_data(Call& call, const JobId& job) {
  PointData d;
  const JobRecord* rec = call.jobs().record(job);
  if (rec != nullptr) {
    d.state = state_text(rec->job.state);
    d.completed = rec->job.state == JobState::completed;
    for (const LogLine& l : rec->log) {
      d.log.push_back(l.text);
    }
    if (!result_vectors(*rec).empty()) {
      d.vectors = result_vectors(*rec);
      return d;
    }
  }
  ResultStore& store = call.results();
  const platform::Path path = store.root / job / "result.raw";
  if (is_safe_job_id(job) && store.files != nullptr && store.files->exists(path)) {
    if (auto plot = store.read_raw(path); plot.ok()) {
      d.vectors = plot.value().vectors;
      if (rec == nullptr) {
        d.state = "completed";
        d.completed = true;
      }
    }
  }
  return d;
}

const RunSet* find_set(const Session& s, std::string_view id) {
  const auto it = std::find_if(s.run_sets.begin(), s.run_sets.end(), [&](const RunSet& r) { return r.spec.id == id; });
  return it == s.run_sets.end() ? nullptr : &*it;
}

diag::Outcome<const RunSet*> run_set_named(Call& call, const std::string& id) {
  if (const RunSet* rs = find_set(call.session, id)) {
    return rs;
  }
  return diag::make("SIM-MEAS-007", "sim stats: no run set " + id);
}

RunSetEvaluation evaluate(Call& call, const RunSet& rs, const TestbenchExtras& e) {
  return evaluate_run_set(rs, e.measurements, e.specs,
                          [&](std::size_t, const JobId& job) { return job_data(call, job); });
}

/// The testbench whose definitions apply to `rs`: the run set's own, else
/// the current one.
const TestbenchExtras& extras_for(Call& call, const RunSet& rs) {
  for (const Testbench& tb : call.session.testbenches) {
    if (tb.name == rs.context.testbench) {
      return extras_of(tb);
    }
  }
  const Testbench* tb = call.current();
  static const TestbenchExtras kNone;
  return tb != nullptr ? extras_of(*tb) : kNone;
}

cmd::Value real_or_empty(const std::optional<double>& v) {
  return v ? cmd::Value{*v} : cmd::Value{std::string{}};
}

// --- meas ---

diag::Status add_measurement(TestbenchExtras& e, Measurement m) {
  std::vector<Measurement> next = e.measurements;
  next.push_back(std::move(m));
  if (auto s = check_measurements(next, dimension_names(e.sweeps)); !s.ok()) {
    return s;
  }
  e.measurements = std::move(next);
  return kDone;
}

Result meas_add(Call& call) {
  auto m = parse_measurement(Args(call.args.begin() + 1, call.args.end()));
  if (!m.ok()) {
    return Call::fail(m.error());
  }
  return call.edit([&](Testbench&, TestbenchExtras& e) { return add_measurement(e, m.value()); });
}

Result meas_expr(Call& call) {
  if (call.args.size() < 3) {
    return call.usage();
  }
  Measurement m;
  m.name = call.args[1];
  m.kind = MeasKind::expression;
  for (std::size_t i = 2; i < call.args.size(); ++i) {
    m.expression += (i == 2 ? "" : " ") + call.args[i];
  }
  return call.edit([&](Testbench&, TestbenchExtras& e) { return add_measurement(e, m); });
}

Result meas_delete(Call& call) {
  if (call.args.size() != 2) {
    return call.usage();
  }
  const std::string& name = call.args[1];
  return call.edit([&](Testbench&, TestbenchExtras& e) -> diag::Status {
    const auto it = std::find_if(e.measurements.begin(), e.measurements.end(),
                                 [&](const Measurement& m) { return same(m.name, name); });
    if (it == e.measurements.end()) {
      return diag::make("SIM-MEAS-007", "sim meas: no measurement " + name);
    }
    std::vector<Measurement> next = e.measurements;
    next.erase(next.begin() + (it - e.measurements.begin()));
    if (auto s = check_measurements(next, dimension_names(e.sweeps)); !s.ok()) {
      return diag::make("SIM-MEAS-002", "sim meas: " + s.error().text);  // an expression still names it
    }
    e.measurements = std::move(next);
    std::erase_if(e.specs, [&](const CornerSpec& s) { return same(s.measurement, name); });
    return kDone;
  });
}

Result meas_list(Call& call, const Testbench& tb) {
  std::vector<std::string> lines;
  for (const Measurement& m : extras_of(tb).measurements) {
    lines.push_back(measurement_text(m) + (m.imported ? " imported" : ""));
  }
  (void)call;
  return Result::success(list_value(lines));
}

/// The dimension values when `job` is a point of a session run set.
DimensionValues job_dimensions(const Session& s, const JobId& job) {
  for (const RunSet& rs : s.run_sets) {
    for (std::size_t i = 0; i < rs.records.size(); ++i) {
      if (rs.records[i].job == job) {
        return point_dimension_values(rs, i);
      }
    }
  }
  return {};
}

Result meas_eval(Call& call, const Testbench& tb) {
  if (call.args.size() != 2) {
    return call.usage();
  }
  const JobId& job = call.args[1];
  const PointData d = job_data(call, job);
  if (!d.vectors) {
    return Call::fail(cmd_codes::kNoJob, "sim: job " + job + " has no results (" + d.state + ")");
  }
  std::vector<diag::Diagnostic> warnings;
  const auto& list = extras_of(tb).measurements;
  const auto values =
      evaluate_point(list, plots_of(*d.vectors), job_dimensions(call.session, job), d.log, &warnings);
  cmd::Value::List out;
  for (std::size_t i = 0; i < list.size(); ++i) {
    out.emplace_back(list[i].name);
    out.push_back(values[i].value ? cmd::Value{*values[i].value} : cmd::Value{"novalue: " + values[i].reason});
  }
  Result r = Result::success(cmd::Value{std::move(out)});
  r.diagnostics = std::move(warnings);
  return r;
}

// --- spec ---

diag::Status check_limit_values(const Limit& l) {
  if (l.kind == Limit::Kind::range && !(l.a < l.b)) {
    return diag::make("SIM-MEAS-006", "sim spec: range needs lo < hi");
  }
  if (l.kind == Limit::Kind::target && !(l.b > 0.0)) {
    return diag::make("SIM-MEAS-006", "sim spec: target needs tol > 0");
  }
  return kDone;
}

}  // namespace

// Shared with stats_given.cpp (sim_command.hpp).
diag::Outcome<Limit> read_limit(const Args& a, std::size_t i, std::size_t& next) {
  const auto kind = i < a.size() ? Call::keyword(a[i], {"min", "max", "range", "target"}) : std::nullopt;
  const std::size_t want = kind && *kind >= 2 ? 2 : 1;
  if (!kind || a.size() < i + 1 + want) {
    return diag::make("SIM-MEAS-006", "sim spec: limit must be min <lo>, max <hi>, range <lo> <hi> or target <t> <tol>");
  }
  Limit l;
  l.kind = static_cast<Limit::Kind>(*kind);
  auto first = parse_sim_number(a[i + 1]);
  auto second = want == 2 ? parse_sim_number(a[i + 2]) : diag::Outcome<double>{0.0};
  if (!first.ok() || !second.ok()) {
    return first.ok() ? second.error() : first.error();
  }
  l.a = first.value();
  l.b = second.value();
  if (auto s = check_limit_values(l); !s.ok()) {
    return s.error();
  }
  next = i + 1 + want;
  return l;
}

namespace {

bool has_measurement(const TestbenchExtras& e, std::string_view name) {
  return std::any_of(e.measurements.begin(), e.measurements.end(), [&](const Measurement& m) { return same(m.name, name); });
}

diag::Status apply_spec_options(const Args& a, std::size_t i, CornerSpec& spec) {
  const auto opts = parse_options(a, i, {"scale", "corners"}, {});
  if (!opts || !opts->positional.empty()) {
    return diag::make("SIM-MEAS-006", "sim spec add: unknown words after the limit");
  }
  if (const std::string* scale = opts->get("scale")) {
    auto v = parse_sim_number(*scale);
    if (!v.ok() || v.value() <= 0.0) {
      return diag::make("SIM-MEAS-006", "sim spec add: -scale needs a positive number");
    }
    spec.limit.scale = v.value();
  }
  if (const std::string* corners = opts->get("corners")) {
    auto list = split_list(*corners);
    if (!list.ok()) {
      return list.error();
    }
    spec.corners = std::move(list.value());
  }
  return kDone;
}

Result spec_add(Call& call) {
  const Args& a = call.args;
  if (a.size() < 3) {
    return call.usage();
  }
  std::size_t next = 0;
  auto limit = read_limit(a, 2, next);
  if (!limit.ok()) {
    return Call::fail(limit.error());
  }
  CornerSpec spec;
  spec.measurement = a[1];
  spec.limit = limit.value();
  if (auto s = apply_spec_options(a, next, spec); !s.ok()) {
    return Call::fail(s.error());
  }
  return call.edit([&](Testbench&, TestbenchExtras& e) -> diag::Status {
    if (!has_measurement(e, spec.measurement)) {
      return diag::make("SIM-MEAS-007", "sim spec: no measurement " + spec.measurement);
    }
    // One specification per measurement: `add` replaces an earlier one (R10-SIM-6).
    std::erase_if(e.specs, [&](const CornerSpec& s) { return same(s.measurement, spec.measurement); });
    e.specs.push_back(spec);
    return kDone;
  });
}

Result spec_override(Call& call) {
  const Args& a = call.args;
  if (a.size() < 5) {
    return call.usage();
  }
  std::size_t next = 0;
  auto limit = read_limit(a, 3, next);
  if (!limit.ok() || next != a.size()) {
    return limit.ok() ? call.usage() : Call::fail(limit.error());
  }
  return call.edit([&](Testbench&, TestbenchExtras& e) -> diag::Status {
    const auto it = std::find_if(e.specs.begin(), e.specs.end(), [&](const CornerSpec& s) { return same(s.measurement, a[1]); });
    if (it == e.specs.end()) {
      return diag::make("SIM-MEAS-007", "sim spec: no specification on " + a[1]);
    }
    Limit l = limit.value();
    l.scale = it->limit.scale;
    std::erase_if(it->overrides, [&](const auto& o) { return o.first == a[2]; });
    it->overrides.emplace_back(a[2], l);
    return kDone;
  });
}

Result spec_delete(Call& call) {
  if (call.args.size() != 2) {
    return call.usage();
  }
  return call.edit([&](Testbench&, TestbenchExtras& e) -> diag::Status {
    if (std::erase_if(e.specs, [&](const CornerSpec& s) { return same(s.measurement, call.args[1]); }) == 0) {
      return diag::make("SIM-MEAS-007", "sim spec: no specification on " + call.args[1]);
    }
    return kDone;
  });
}

std::string limit_text(const Limit& l) {
  switch (l.kind) {
    case Limit::Kind::min: return "min " + format_g12(l.a);
    case Limit::Kind::max: return "max " + format_g12(l.a);
    case Limit::Kind::range: return "range " + format_g12(l.a) + " " + format_g12(l.b);
    case Limit::Kind::target: return "target " + format_g12(l.a) + " " + format_g12(l.b);
  }
  return {};
}

Result spec_list(const Testbench& tb) {
  std::vector<std::string> lines;
  for (const CornerSpec& s : extras_of(tb).specs) {
    std::string line = s.measurement + " " + limit_text(s.limit);
    if (s.limit.scale) {
      line += " -scale " + format_g12(*s.limit.scale);
    }
    for (const std::string& c : s.corners) {
      line += " -corners " + c;
    }
    for (const auto& [glob, l] : s.overrides) {
      line += " override " + glob + " " + limit_text(l);
    }
    lines.push_back(std::move(line));
  }
  return Result::success(list_value(lines));
}

// --- stats ---

cmd::Value stats_pairs(const StatisticsRow& r) {
  const Descriptive& d = r.stats;
  cmd::Value::List out{cmd::Value{"group"},    cmd::Value{r.group},
                       cmd::Value{"measurement"}, cmd::Value{r.measurement},
                       cmd::Value{"n"},        cmd::Value{static_cast<std::int64_t>(d.n)},
                       cmd::Value{"excluded"}, cmd::Value{static_cast<std::int64_t>(d.excluded)}};
  const std::vector<std::pair<const char*, std::optional<double>>> fields{
      {"mean", d.mean},     {"std", d.stddev},    {"min", d.min},           {"p25", d.p25},
      {"median", d.median}, {"p75", d.p75},       {"max", d.max},           {"lsl", r.capability.lsl},
      {"usl", r.capability.usl}, {"cp", r.capability.cp}, {"cpk", r.capability.cpk}, {"yield", r.yield.yield},
      {"yield_lo", r.yield.lo}, {"yield_hi", r.yield.hi}};
  for (const auto& [key, v] : fields) {
    out.emplace_back(key);
    out.push_back(real_or_empty(v));
  }
  return cmd::Value{std::move(out)};
}

Result stats_summary(Call& call, const RunSet& rs) {
  const auto opts = parse_options(call.args, 1, {"group"}, {});
  if (!opts || opts->positional.size() > 1) {
    return call.usage();
  }
  const TestbenchExtras& e = extras_for(call, rs);
  const RunSetEvaluation ev = evaluate(call, rs, e);
  const std::string group = opts->get("group") ? *opts->get("group") : "all";
  cmd::Value::List rows;
  for (const StatisticsRow& r : run_set_statistics(ev, e.measurements, e.specs)) {
    const bool wanted = r.group == group && (opts->positional.empty() || same(r.measurement, opts->positional[0]));
    if (wanted) {
      rows.push_back(stats_pairs(r));
    }
  }
  if (rows.empty()) {
    return Call::fail(diag::make("SIM-MEAS-007", "sim stats: no statistics for group " + group +
                                                     (opts->positional.empty() ? "" : " and " + opts->positional[0])));
  }
  return Result::success(opts->positional.empty() ? cmd::Value{std::move(rows)} : rows.front());
}

Result stats_yield(Call& call, const RunSet& rs) {
  const TestbenchExtras& e = extras_for(call, rs);
  const YieldInterval y = run_set_yield(evaluate(call, rs, e));
  return Result::success(cmd::Value{cmd::Value::List{cmd::Value{"yield"}, real_or_empty(y.yield), cmd::Value{"lo"},
                                                     real_or_empty(y.lo), cmd::Value{"hi"}, real_or_empty(y.hi)}});
}

// A numeric column: a measurement, a dimension value or `mc`.
diag::Outcome<std::vector<std::optional<double>>> column(const RunSet& rs, const RunSetEvaluation& ev,
                                                         const TestbenchExtras& e, const std::string& name) {
  std::vector<std::optional<double>> out;
  const auto it = std::find_if(e.measurements.begin(), e.measurements.end(), [&](const Measurement& m) { return same(m.name, name); });
  for (std::size_t i = 0; i < ev.values.size(); ++i) {
    if (it != e.measurements.end()) {
      out.push_back(ev.values[i][static_cast<std::size_t>(it - e.measurements.begin())].value);
      continue;
    }
    const DimensionValues dims = point_dimension_values(rs, i);
    const auto d = dims.find(ascii_lower(name));
    if (d == dims.end()) {
      return diag::make("SIM-MEAS-007", "sim stats corr: no column " + name);
    }
    out.emplace_back(d->second);
  }
  return out;
}

Result stats_corr(Call& call, const RunSet& rs) {
  const auto opts = parse_options(call.args, 2, {}, {"spearman"});
  if (!opts || opts->positional.size() != 2) {
    return call.usage();
  }
  const TestbenchExtras& e = extras_for(call, rs);
  const RunSetEvaluation ev = evaluate(call, rs, e);
  auto x = column(rs, ev, e, opts->positional[0]);
  auto y = column(rs, ev, e, opts->positional[1]);
  if (!x.ok() || !y.ok()) {
    return Call::fail(x.ok() ? y.error() : x.error());
  }
  const auto r = opts->has("spearman") ? spearman(x.value(), y.value()) : pearson(x.value(), y.value());
  return Result::success(real_or_empty(r));
}

std::string matrix_csv(const CornerMatrix& m) {
  std::vector<std::string> header{"corner", "verdict"};
  header.insert(header.end(), m.columns.begin(), m.columns.end());
  std::string out;
  for (std::size_t i = 0; i < header.size(); ++i) {
    out += (i == 0 ? "" : ",") + csv_field(header[i]);
  }
  out += "\n";
  for (const MatrixRow& row : m.rows) {
    out += csv_field(row.corner) + "," + std::string{verdict_name(row.verdict)};
    for (const MatrixCell& c : row.cells) {
      out += "," + (c.value ? format_g17(*c.value) : std::string{});
    }
    out += "\n";
  }
  return out;
}

std::string runset_json_text(Call& call, const RunSet& rs) {
  // The folder of simulation-sweeps "Run set storage", as store_run_set_files writes it.
  auto text = call.ctx.services().files.read(platform::Path{"simulations"} / rs.context.testbench / rs.spec.id /
                                             "runset.json");
  return text.ok() ? text.value() : std::string{};
}

Result stats_export(Call& call, const RunSet& rs) {
  const auto opts = parse_options(call.args, 2, {"format"}, {});
  if (!opts || opts->positional.size() != 1) {
    return call.usage();
  }
  const std::string* f = opts->get("format");
  const auto format = f ? Call::keyword(*f, {"points", "statistics", "matrix", "json"}) : std::optional<std::size_t>{0};
  if (!format) {
    return Call::fail(diag::make("SIM-MEAS-006", "sim stats export: bad format \"" + *f + "\""));
  }
  const TestbenchExtras& e = extras_for(call, rs);
  const RunSetEvaluation ev = evaluate(call, rs, e);
  std::string text;
  switch (*format) {
    case 0: text = points_table_csv(ev.points); break;
    case 1: text = statistics_csv(run_set_statistics(ev, e.measurements, e.specs)); break;
    case 2: text = matrix_csv(run_set_matrix(rs, ev, e.measurements, e.specs)); break;
    default: text = results_json(runset_json_text(call, rs), ev.points, run_set_statistics(ev, e.measurements, e.specs));
  }
  const std::string& file = opts->positional[0];
  if (auto s = call.ctx.services().files.write_atomic(file, text); !s.ok()) {
    return Call::fail(diag::make("SIM-MEAS-009", "sim stats export: cannot write " + file + ": " + s.error().text));
  }
  return Result::success(cmd::Value{file});
}

}  // namespace

Result meas_cmd(Call& call) {
  auto tb = call.require_testbench();
  if (!tb.ok()) {
    return Call::fail(tb.error());
  }
  const auto k = call.args.empty() ? std::nullopt : Call::keyword(call.args[0], {"add", "expr", "delete", "list", "eval"});
  if (!k) {
    return call.usage();
  }
  switch (*k) {
    case 0: return meas_add(call);
    case 1: return meas_expr(call);
    case 2: return meas_delete(call);
    case 3: return call.args.size() == 1 ? meas_list(call, *tb.value()) : call.usage();
    default: return meas_eval(call, *tb.value());
  }
}

Result spec_cmd(Call& call) {
  auto tb = call.require_testbench();
  if (!tb.ok()) {
    return Call::fail(tb.error());
  }
  const auto k = call.args.empty() ? std::nullopt : Call::keyword(call.args[0], {"add", "override", "delete", "list"});
  if (!k) {
    return call.usage();
  }
  switch (*k) {
    case 0: return spec_add(call);
    case 1: return spec_override(call);
    case 2: return spec_delete(call);
    default: return call.args.size() == 1 ? spec_list(*tb.value()) : call.usage();
  }
}

Result stats_cmd(Call& call) {
  const Args& a = call.args;
  if (a.empty()) {
    return call.usage();
  }
  const auto k = Call::keyword(a[0], {"yield", "corr", "export", "given"});
  const bool sub = k.has_value() && find_set(call.session, a[0]) == nullptr;  // a run set id wins
  if (sub && a.size() < 2) {
    return call.usage();
  }
  if (sub && *k == 3) {
    return stats_given(call);  // R14-SIM-2: statistics of given values, no run set
  }
  auto rs = run_set_named(call, sub ? a[1] : a[0]);
  if (!rs.ok()) {
    return Call::fail(rs.error());
  }
  if (!sub) {
    return stats_summary(call, *rs.value());
  }
  switch (*k) {
    case 0: return a.size() == 2 ? stats_yield(call, *rs.value()) : call.usage();
    case 1: return stats_corr(call, *rs.value());
    default: return stats_export(call, *rs.value());
  }
}

namespace {

bool all_final(Call& call, const RunSet& rs) {
  return std::all_of(rs.records.begin(), rs.records.end(), [&](const PointRecord& r) {
    const auto s = call.jobs().state(r.job);
    return s && (*s == JobState::completed || *s == JobState::failed || *s == JobState::cancelled);
  });
}

std::string run_set_state(const RunSetEvaluation& e) {
  bool all_completed = true;
  bool cancelled = false;
  for (const PointRow& r : e.points.rows) {
    all_completed = all_completed && r.state == "completed";
    cancelled = cancelled || r.state == "cancelled";
  }
  return all_completed ? "completed" : (cancelled ? "cancelled" : "failed");
}

std::vector<std::string> measured_vectors(const std::vector<Measurement>& list) {
  std::vector<std::string> out;
  for (const Measurement& m : list) {
    for (std::string& v : referenced_vectors(m)) {
      out.push_back(std::move(v));
    }
  }
  return out;
}

// One point folder; result.raw as `keep` allows (measurements were taken
// from the full vectors first).
bool store_point(Call& call, const RunSet& rs, std::size_t i, const RunSetEvaluation& e, Retention keep,
                 const std::vector<std::string>& referenced, const platform::Path& folder) {
  const JobRecord* rec = call.jobs().record(rs.records[i].job);
  if (rec == nullptr) {
    return true;  // never submitted (stopped early)
  }
  std::vector<diag::Diagnostic> warnings;
  auto deck = rs.point_deck(i, warnings);
  const PreparedDeck point_deck = deck.ok() ? std::move(deck.value()) : rs.context.base;
  const bool failed = rec->job.state != JobState::completed;
  const bool failed_spec = !e.points.rows[i].pass && !failed;
  const std::vector<Vector> kept = retained_vectors(keep, result_vectors(*rec), referenced);
  const bool raw = keeps_raw(keep, rs.points[i], failed, failed_spec);
  return store_point_files(call.ctx.services().files, folder / ("p" + std::to_string(i)), *rec, point_deck,
                           raw ? &kept : nullptr);
}

}  // namespace

std::optional<std::vector<Vector>> point_vectors_to_keep(Call& call, const RunSet& rs, std::size_t index,
                                                         const std::vector<Vector>& vectors) {
  const Retention keep = rs.keep.value_or(default_retention(rs.points.size()));
  const bool whole_raw = index < rs.points.size() && keep == Retention::none &&
                         keeps_raw(keep, rs.points[index], false, false);  // point 0, a nominal point
  if ((keep != Retention::none && keep != Retention::measured) || whole_raw) {
    return std::nullopt;
  }
  return retained_vectors(Retention::measured, vectors, measured_vectors(extras_for(call, rs).measurements));
}

bool store_run_set_files(Call& call, RunSet& rs) {
  if (rs.stored || !all_final(call, rs)) {
    return true;
  }
  rs.stored = true;
  const TestbenchExtras& e = extras_for(call, rs);
  const RunSetEvaluation ev = evaluate(call, rs, e);
  const Retention keep = rs.keep.value_or(default_retention(rs.points.size()));
  std::vector<std::string> names;
  std::vector<PointResult> rows;
  for (const Measurement& m : e.measurements) {
    names.push_back(m.name);
  }
  for (const PointRow& r : ev.points.rows) {
    PointResult p{r.index, r.job, r.state, {}};
    for (const MeasValue& v : r.measurements) {
      p.measurements.push_back(v.value);
    }
    rows.push_back(std::move(p));
  }
  RunSetInfo info;
  info.state = run_set_state(ev);
  info.keep = keep;
  info.pdk = rs.context.base.descriptor.pdk;
  info.descriptor_version = rs.context.base.descriptor.version;
  const platform::Path folder = platform::Path{"simulations"} / rs.context.testbench / rs.spec.id;
  platform::FileSystem& files = call.ctx.services().files;
  bool ok = store_run_set(files, folder, rs, info, names, rows).ok();
  const std::vector<std::string> referenced = measured_vectors(e.measurements);
  for (std::size_t i = 0; i < rs.points.size() && i < rs.records.size(); ++i) {
    ok = store_point(call, rs, i, ev, keep, referenced, folder) && ok;
  }
  if (!ok) {
    call.ctx.emit(diag::make("SIM-RUNSET-016", "sim: run set " + rs.spec.id + " could not be stored in " +
                                                   folder.generic_string()));
  }
  return ok;
}

std::vector<std::size_t> failed_corner_levels(Call& call, const RunSet& rs) {
  const TestbenchExtras& e = extras_for(call, rs);
  return failed_corners(run_set_matrix(rs, evaluate(call, rs, e), e.measurements, e.specs));
}

Result corner_matrix_of(Call& call, const RunSet& rs) {
  const TestbenchExtras& e = extras_for(call, rs);
  const RunSetEvaluation ev = evaluate(call, rs, e);
  cmd::Value::List rows;
  for (const auto& row : matrix_lists(run_set_matrix(rs, ev, e.measurements, e.specs))) {
    rows.emplace_back(list_value(row));
  }
  return Result::success(cmd::Value{std::move(rows)});
}

}  // namespace hefesto::sim::cmdimpl
