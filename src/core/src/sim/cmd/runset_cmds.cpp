// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Run-set options of `sim` over the sim/runset library: sweep, doe and
// runset (simulation-sweeps "Sweep command options"), corners
// (simulation-corners "Corner command options"), mc
// (simulation-monte-carlo "Monte Carlo command options") and `run -all`.
// Without `-wait` every point is queued at once (sim::execute); with
// `-wait` a RunSetRunner submits them windowed and applies early stopping.
//
// Owner: SIMCMD.

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <utility>

#include "hefesto/sim/cmd/codes.hpp"
#include "hefesto/sim/cmd/commands.hpp"
#include "hefesto/sim/deck/spice_text.hpp"
#include "hefesto/sim/engine/job_manager.hpp"
#include "hefesto/sim/runset/runset.hpp"
#include "sim/cmd/sim_command.hpp"

namespace hefesto::sim::cmdimpl {

namespace {

const diag::Status kDone = diag::Done{};

bool same_name(std::string_view a, std::string_view b) {
  return ascii_lower(a) == ascii_lower(b);
}

diag::Diagnostic usage_of(std::string_view option) {
  return diag::make(cmd_codes::kUsage, "Usage: sim " + std::string{option_syntax(option)});
}

diag::Outcome<double> number_arg(const std::string* word, double fallback) {
  return word == nullptr ? diag::Outcome<double>{fallback} : parse_sim_number(*word);
}

/// A whole number in [lo, hi] for `what`.
diag::Outcome<std::uint32_t> count_arg(const std::string* word, std::uint32_t fallback, std::string_view what) {
  auto v = number_arg(word, fallback);
  if (!v.ok()) {
    return v.error();
  }
  if (v.value() != std::floor(v.value()) || v.value() < 0.0 || v.value() > 4294967295.0) {
    return diag::make(cmd_codes::kValue, "sim: " + std::string{what} + " must be a whole number");
  }
  return static_cast<std::uint32_t>(v.value());
}

// --- run sets ---

double nominal_supply(const Testbench& tb) {
  const auto& supplies = extras_of(tb).supplies;
  for (const Stimulus& s : tb.stimuli) {
    if (s.kind == Stimulus::Kind::dc && !s.values.empty() &&
        std::find(supplies.begin(), supplies.end(), s.name) != supplies.end()) {
      return s.values.front();
    }
  }
  return 1.0;
}

diag::Outcome<Dimension> corner_set_dimension(const Testbench& tb) {
  const auto table = corner_table(tb);
  if (!table) {
    return diag::make("SIM-RUNSET-007", "sim corners: PDK " + tb.pdk + " has no corner table");
  }
  const std::string& chosen = extras_of(tb).corner_set;
  auto levels = expand_corner_set(*table, chosen.empty() ? table->default_set : chosen, nominal_supply(tb));
  if (!levels.ok()) {
    return levels.error();
  }
  return corner_dimension(std::move(levels.value()));
}

/// The dimensions of `runset run`: the selected corner set, the sweeps,
/// the DOE block, then Monte Carlo (design D14 order).
diag::Outcome<std::vector<Dimension>> runset_dimensions(const Testbench& tb) {
  const TestbenchExtras& e = extras_of(tb);
  std::vector<Dimension> dims;
  if (!e.corner_set.empty()) {
    auto corner = corner_set_dimension(tb);
    if (!corner.ok()) {
      return corner.error();
    }
    dims.push_back(std::move(corner.value()));
  }
  for (const SweepDefinition& s : e.sweeps) {
    auto d = sweep_dimension(s);
    if (!d.ok()) {
      return d.error();
    }
    dims.push_back(std::move(d.value()));
  }
  if (e.doe) {
    auto d = doe_dimension(*e.doe);
    if (!d.ok()) {
      return d.error();
    }
    dims.push_back(std::move(d.value()));
  }
  if (e.monte_carlo) {
    auto d = mc_dimension(*e.monte_carlo);
    if (!d.ok()) {
      return d.error();
    }
    dims.push_back(std::move(d.value()));
  }
  return dims;
}

std::size_t find_run_set(const Session& s, std::string_view id) {
  const auto it = std::find_if(s.run_sets.begin(), s.run_sets.end(), [&](const RunSet& r) { return r.spec.id == id; });
  return static_cast<std::size_t>(it - s.run_sets.begin());
}

diag::Outcome<RunSet> make_run_set(Call& call, const Testbench& tb, std::vector<Dimension> dims) {
  if (dims.empty()) {
    return diag::make("SIM-RUNSET-002", "Run set has no points");
  }
  RunSet rs;
  rs.spec.id = make_run_set_id(call.ctx.services().clock.wall_now(), tb.name,
                               [&](std::string_view id) { return find_run_set(call.session, id) < call.session.run_sets.size(); });
  rs.spec.dimensions = std::move(dims);
  auto base = call.prepare_deck(tb);
  if (!base.ok()) {
    return base.error();
  }
  const TestbenchExtras& e = extras_of(tb);
  rs.context.testbench = tb.name;
  rs.context.base = std::move(base.value());
  rs.context.corners = corner_table(tb);
  // No corner selected: the PDK's default corner (Monte Carlo needs a real
  // process corner, Q-SIMADV-8 (a)).
  rs.context.corner = !tb.corner.empty() ? tb.corner : rs.context.corners ? rs.context.corners->default_corner : "default";
  rs.context.supply_sources = e.supplies;
  rs.context.monte_carlo = e.monte_carlo;
  rs.context.stat_parameters = e.stat_parameters;
  rs.context.dut_subckt = tb.dut.kind == CircuitSource::Kind::spice ? tb.subckt : std::string{};
  if (auto status = rs.prepare(); !status.ok()) {
    return status.error();
  }
  return rs;
}

bool is_final(JobState s) {
  return s == JobState::completed || s == JobState::failed || s == JobState::cancelled;
}

struct RunSetTally {
  std::size_t done = 0;
  std::size_t completed = 0;
  std::size_t cancelled = 0;
  std::size_t paused = 0;
  std::size_t started = 0;
  double progress = 0.0;
};

RunSetTally tally(const RunSet& rs, const JobManager& jobs) {
  RunSetTally t;
  for (const PointRecord& r : rs.records) {
    const JobRecord* rec = jobs.record(r.job);
    if (rec == nullptr) {
      continue;
    }
    const JobState s = rec->job.state;
    t.started += s != JobState::queued ? 1U : 0U;
    t.paused += s == JobState::paused ? 1U : 0U;
    t.cancelled += s == JobState::cancelled ? 1U : 0U;
    t.completed += s == JobState::completed ? 1U : 0U;
    t.done += is_final(s) ? 1U : 0U;
    t.progress += is_final(s) ? 1.0 : rec->progress;
  }
  return t;
}

/// `<state> <done>/<total> <progress>` of "Run set execution".
cmd::Value run_set_status(const RunSet& rs, const JobManager& jobs) {
  const RunSetTally t = tally(rs, jobs);
  const std::size_t total = rs.records.size();
  std::string state = "running";
  if (t.done == total) {
    state = t.completed == total ? "completed" : (t.cancelled != 0 ? "cancelled" : "failed");
  } else if (t.paused != 0) {
    state = "paused";
  } else if (t.started == 0) {
    state = "queued";
  }
  const double progress = total == 0 ? 1.0 : t.progress / static_cast<double>(total);
  return cmd::Value{cmd::Value::List{cmd::Value{state}, cmd::Value{std::to_string(t.done) + "/" + std::to_string(total)},
                                     cmd::Value{progress}}};
}

std::string status_state(const RunSet& rs, const JobManager& jobs) {
  return std::get<std::string>(std::get<cmd::Value::List>(run_set_status(rs, jobs).data()).front().data());
}

/// R10-PERF-3 (M9 R13): once a point's job ended, frees the vectors its
/// retention and measurements no longer need (point_vectors_to_keep), so a
/// `-keep none` or `measured` run set of many large points holds only what
/// it measures. `trimmed` marks the points already done.
void trim_finished_points(Call& call, const RunSet& rs, std::vector<bool>& trimmed) {
  JobManager& jobs = call.jobs();
  trimmed.resize(rs.records.size(), false);
  for (std::size_t i = 0; i < rs.records.size(); ++i) {
    const JobRecord* rec = trimmed[i] ? nullptr : jobs.record(rs.records[i].job);
    if (rec == nullptr || !is_final(rec->job.state)) {
      continue;
    }
    trimmed[i] = true;
    if (auto kept = point_vectors_to_keep(call, rs, i, result_vectors(*rec))) {
      (void)jobs.retain_vectors(rs.records[i].job, std::move(*kept));
    }
  }
}

void run_to_end(Call& call, const RunSet& rs, RunSetRunner& runner) {
  JobManager& jobs = call.jobs();
  std::vector<bool> trimmed;
  while (runner.state() == RunSetState::running || runner.state() == RunSetState::queued) {
    jobs.poll_for(std::chrono::milliseconds(5));
    runner.update();
    trim_finished_points(call, rs, trimmed);
  }
  trim_finished_points(call, rs, trimmed);
}

/// Queues (or with `wait` runs) `rs`, keeps it in the session and stores
/// its point jobs; returns the run set's index. Each point's Job::dut is
/// its deck's (the run set's prepared deck, M9 R5).
diag::Outcome<std::size_t> launch(Call& call, RunSet rs, bool wait) {
  JobManager& jobs = call.jobs();
  if (wait) {
    RunSetRunner runner{rs, jobs};
    if (auto status = runner.start(); !status.ok()) {
      return status.error();
    }
    run_to_end(call, rs, runner);
  } else if (auto status = execute(rs, jobs); !status.ok()) {
    return status.error();
  }
  for (const PointRecord& r : rs.records) {
    if (jobs.record(r.job) != nullptr) {
      call.remember_job(r.job);
    }
  }
  call.session.run_sets.push_back(std::move(rs));
  return call.session.run_sets.size() - 1;
}

Result run_set_result(Call& call, diag::Outcome<RunSet> rs, bool wait) {
  if (!rs.ok()) {
    return Call::fail(rs.error());
  }
  auto index = launch(call, std::move(rs.value()), wait);
  if (!index.ok()) {
    return Call::fail(index.error());
  }
  RunSet& set = call.session.run_sets[index.value()];
  if (wait) {
    (void)store_run_set_files(call, set);  // M9 R10: "Run set storage" (task 15.1)
  }
  const std::string state = status_state(set, call.jobs());
  if (wait && state != "completed") {
    return Call::fail(cmd_codes::kRunSet, "sim: run set " + set.spec.id + " " + state);
  }
  return Result::success(cmd::Value{set.spec.id});
}

Result start_runset(Call& call, bool wait, std::optional<Retention> keep = std::nullopt) {
  auto tb = call.require_testbench();
  if (!tb.ok()) {
    return Call::fail(tb.error());
  }
  call.jobs();
  if (call.session.engine == EngineStatus::unavailable) {
    return Call::fail(cmd_codes::kEngine, "simulation engine unavailable: " + call.session.engine_reason);
  }
  auto dims = runset_dimensions(*tb.value());
  if (!dims.ok()) {
    return Call::fail(dims.error());
  }
  auto rs = make_run_set(call, *tb.value(), std::move(dims.value()));
  if (rs.ok()) {
    rs.value().keep = keep;
  }
  return run_set_result(call, std::move(rs), wait);
}

diag::Outcome<const RunSet*> run_set_arg(Call& call, std::size_t i) {
  const auto& sets = call.session.run_sets;
  if (i >= call.args.size()) {
    if (sets.empty()) {
      return diag::make(cmd_codes::kRunSet, "sim runset: no run set");
    }
    return &sets.back();
  }
  const std::size_t k = find_run_set(call.session, call.args[i]);
  if (k >= sets.size()) {
    return diag::make(cmd_codes::kRunSet, "sim runset: no run set " + call.args[i]);
  }
  return &sets[k];
}

Result runset_control(Call& call, std::size_t op) {
  auto rs = run_set_arg(call, 1);
  if (!rs.ok() || call.args.size() != 2) {
    return rs.ok() ? call.usage() : Call::fail(rs.error());
  }
  JobManager& jobs = call.jobs();
  for (const PointRecord& r : rs.value()->records) {
    const auto state = jobs.state(r.job);
    if (!state || is_final(*state)) {
      continue;
    }
    diag::Status s = op == 0 ? jobs.pause(r.job) : op == 1 ? jobs.resume(r.job) : jobs.cancel(r.job);
    (void)s;  // a point between states refuses; the others still change
  }
  jobs.poll();
  return Result::success();
}

Result runset_points(Call& call) {
  auto rs = run_set_arg(call, 1);
  if (!rs.ok()) {
    return Call::fail(rs.error());
  }
  cmd::Value::List rows;
  for (const PointResult& p : point_results(*rs.value(), call.jobs())) {
    rows.emplace_back(cmd::Value::List{cmd::Value{static_cast<std::int64_t>(p.index)}, cmd::Value{p.job},
                                       cmd::Value{p.state}});
  }
  return Result::success(cmd::Value{std::move(rows)});
}

Result runset_rerun(Call& call) {
  auto rs = run_set_arg(call, 1);
  if (!rs.ok() || call.args.size() != 3) {
    return rs.ok() ? call.usage() : Call::fail(rs.error());
  }
  auto index = count_arg(&call.args[2], 0, "index");
  if (!index.ok()) {
    return Call::fail(index.error());
  }
  const RunSet& set = *rs.value();
  std::vector<diag::Diagnostic> warnings;
  auto deck = set.point_deck(index.value(), warnings);
  if (!deck.ok()) {
    return Call::fail(deck.error());
  }
  const RunPoint& p = set.points[index.value()];
  auto id = call.jobs().submit(std::move(deck.value()),
                               JobOptions{set.context.testbench, p.corner.empty() ? set.context.corner : p.corner,
                                          set.records[index.value()].job, p.seed});  // Job::dut: the deck's
  if (!id.ok()) {
    return Call::fail(diag::make("SIM-RUNSET-018", "sim runset rerun: " + id.error().text));
  }
  call.jobs().poll();
  return Result::success(cmd::Value{id.value()});
}

// --- sweep ---

diag::Outcome<SweepDefinition> read_list_sweep(const Args& a) {
  SweepDefinition s;
  s.variable = a[1];
  s.mode = SweepDefinition::Mode::list;
  for (std::size_t i = 3; i < a.size(); ++i) {
    auto v = parse_sim_list(a[i]);
    if (!v.ok()) {
      return v.error();
    }
    s.values.insert(s.values.end(), v.value().begin(), v.value().end());
  }
  return s;
}

/// `lin <start> <stop> -points <n>|-step <s>` (mode 0), `dec|oct <start>
/// <stop> <m>` (modes 1, 2).
diag::Outcome<SweepDefinition> read_range_sweep(const Args& a, std::size_t mode) {
  const auto opts = parse_options(a, 3, {"points", "step"}, {});
  const std::size_t want = mode == 0 ? 2 : 3;
  if (!opts || opts->positional.size() != want || (mode == 0) != (opts->values.size() == 1)) {
    return usage_of("sweep");
  }
  SweepDefinition s;
  s.variable = a[1];
  auto start = parse_sim_number(opts->positional[0]);
  auto stop = parse_sim_number(opts->positional[1]);
  if (!start.ok() || !stop.ok()) {
    return !start.ok() ? start.error() : stop.error();
  }
  s.start = start.value();
  s.stop = stop.value();
  if (const std::string* step = opts->get("step")) {
    auto v = parse_sim_number(*step);
    if (!v.ok()) {
      return v.error();
    }
    s.mode = SweepDefinition::Mode::lin_step;
    s.step = v.value();
    return s;
  }
  auto count = count_arg(mode == 0 ? opts->get("points") : &opts->positional[2], 0, "points");
  if (!count.ok()) {
    return count.error();
  }
  s.count = count.value();
  constexpr std::array<SweepDefinition::Mode, 3> kModes{SweepDefinition::Mode::lin_points, SweepDefinition::Mode::dec,
                                                        SweepDefinition::Mode::oct};
  s.mode = kModes[mode];
  return s;
}

diag::Outcome<SweepDefinition> read_sweep(const Args& a) {
  const auto mode = a.size() < 4 ? std::nullopt : Call::keyword(a[2], {"lin", "dec", "oct", "list"});
  if (!mode) {
    return usage_of("sweep");
  }
  return *mode == 3 ? read_list_sweep(a) : read_range_sweep(a, *mode);
}

std::string sweep_mode_name(SweepDefinition::Mode m) {
  constexpr std::array<const char*, 5> kNames{"lin", "lin", "dec", "oct", "list"};
  return kNames[static_cast<std::size_t>(m)];
}

Result sweep_add(Call& call) {
  auto def = read_sweep(call.args);
  if (!def.ok()) {
    return Call::fail(def.error());
  }
  auto var = parse_sweep_variable(def.value().variable);
  if (!var.ok()) {
    return Call::fail(var.error());
  }
  if (auto levels = sweep_levels(def.value(), kMaxRunSetPoints); !levels.ok()) {
    return Call::fail(levels.error());
  }
  return call.edit([&](Testbench& tb, TestbenchExtras& e) -> diag::Status {
    if (var.value().kind == SweepVariableRef::Kind::source) {
      if (auto s = check_source_variable(var.value(), tb.stimuli); !s.ok()) {
        return s;
      }
    }
    for (const SweepDefinition& s : e.sweeps) {
      auto other = parse_sweep_variable(s.variable);
      if (other.ok() && other.value().same_as(var.value())) {
        return diag::make("SIM-RUNSET-004", "Sweep " + def.value().variable + " is already a dimension");
      }
    }
    e.sweeps.push_back(def.value());
    return kDone;
  });
}

// --- corners ---

std::string corner_line(const CornerDefinition& c) {
  constexpr std::array<const char*, 3> kKinds{"process", "mismatch", "statistical"};
  std::string line = c.name + " " + kKinds[static_cast<std::size_t>(c.kind)];
  for (const auto& [var, word] : c.words) {
    if (word != "-") {
      line += " " + word;
    }
  }
  return line;
}

Result corners_list(Call& call, const Testbench& tb) {
  const bool pdk_only = call.args.size() == 2 && same_name(call.args[1], "-pdk");
  if (call.args.size() > 2 || (call.args.size() == 2 && !pdk_only)) {
    return call.usage();
  }
  std::optional<CornerTable> table;
  if (pdk_only) {
    if (auto t = bundled_corner_table(tb.pdk); t.ok()) {
      table = std::move(t.value());
    }
  } else {
    table = corner_table(tb);
  }
  std::vector<std::string> lines;
  if (table) {
    for (const CornerDefinition& c : table->corners) {
      lines.push_back(corner_line(c));
    }
  }
  return Result::success(list_value(lines));
}

Result corners_sets(Call& call, const Testbench& tb) {
  const auto table = corner_table(tb);
  std::vector<std::string> names;
  if (table) {
    const std::string& chosen = extras_of(tb).corner_set.empty() ? table->default_set : extras_of(tb).corner_set;
    for (const CornerSetDefinition& s : table->sets) {
      names.push_back(s.name == chosen ? s.name + " *" : s.name);
    }
  }
  (void)call;
  return Result::success(list_value(names));
}

/// One `-temp`, `-supply` or `-param <p>=<v>` option of `corners define`.
diag::Status read_corner_option(CornerDefinition& c, const std::string& name, const std::string& value) {
  if (name == "param") {
    const auto eq = value.find('=');
    if (eq == std::string::npos || eq == 0) {
      return usage_of("corners");
    }
    c.params.emplace_back(value.substr(0, eq), value.substr(eq + 1));
    return kDone;
  }
  auto v = parse_sim_number(value);
  if (!v.ok()) {
    return v.error();
  }
  (name == "temp" ? c.temperature : c.supply) = v.value();
  return kDone;
}

/// `<var>=<word>` words, `-temp`, `-supply` and `-param <p>=<v>` of
/// `corners define`.
diag::Outcome<CornerDefinition> read_corner(const Args& a) {
  const auto opts = parse_options(a, 2, {"temp", "supply", "param"}, {});
  if (!opts || opts->positional.empty()) {
    return usage_of("corners");
  }
  CornerDefinition c;
  c.name = a[1];
  for (const std::string& w : opts->positional) {
    const auto eq = w.find('=');
    if (eq == std::string::npos || eq == 0 || eq + 1 == w.size()) {
      return usage_of("corners");
    }
    c.words.emplace_back(w.substr(0, eq), w.substr(eq + 1));
  }
  for (const auto& [name, value] : opts->values) {
    if (auto s = read_corner_option(c, name, value); !s.ok()) {
      return s.error();
    }
  }
  return c;
}

Result corners_define(Call& call) {
  if (call.args.size() < 3) {
    return call.usage();
  }
  auto def = read_corner(call.args);
  if (!def.ok()) {
    return Call::fail(def.error());
  }
  return call.edit([&](Testbench& tb, TestbenchExtras& e) -> diag::Status {
    if (const auto table = bundled_corner_table(tb.pdk); table.ok()) {
      if (auto s = check_corner_words(table.value(), def.value()); !s.ok()) {
        return s;
      }
    }
    std::erase_if(e.user_corners.corners, [&](const CornerDefinition& c) { return c.name == def.value().name; });
    e.user_corners.corners.push_back(def.value());
    return kDone;
  });
}

diag::Outcome<CornerTuple> read_tuple(std::string_view w) {
  const auto a = w.find(':');
  const auto b = a == std::string_view::npos ? a : w.find(':', a + 1);
  if (b == std::string_view::npos || a == 0) {
    return usage_of("corners");
  }
  auto t = parse_sim_number(w.substr(a + 1, b - a - 1));
  auto k = parse_sim_number(w.substr(b + 1));
  if (!t.ok() || !k.ok()) {
    return !t.ok() ? t.error() : k.error();
  }
  return CornerTuple{std::string{w.substr(0, a)}, t.value(), k.value()};
}

diag::Outcome<CornerSetDefinition> read_corner_set(const Args& a) {
  CornerSetDefinition set;
  set.name = a[1];
  if (a.size() >= 4 && same_name(a[2], "-tuples")) {
    for (std::size_t i = 3; i < a.size(); ++i) {
      auto t = read_tuple(a[i]);
      if (!t.ok()) {
        return t.error();
      }
      set.tuples.push_back(std::move(t.value()));
    }
    return set;
  }
  const auto opts = parse_options(a, 2, {"temp", "supply"}, {});
  if (!opts || opts->positional.empty() || !opts->get("temp") || !opts->get("supply")) {
    return usage_of("corners");
  }
  auto temps = parse_sim_list(*opts->get("temp"));
  auto supplies = parse_sim_list(*opts->get("supply"));
  if (!temps.ok() || !supplies.ok()) {
    return !temps.ok() ? temps.error() : supplies.error();
  }
  set.corners = opts->positional;
  set.temperatures = std::move(temps.value());
  set.supplies = std::move(supplies.value());
  return set;
}

Result corners_set(Call& call) {
  if (call.args.size() < 3) {
    return call.usage();
  }
  auto set = read_corner_set(call.args);
  if (!set.ok()) {
    return Call::fail(set.error());
  }
  return call.edit([&](Testbench& tb, TestbenchExtras& e) -> diag::Status {
    std::erase_if(e.user_corners.sets, [&](const CornerSetDefinition& s) { return s.name == set.value().name; });
    e.user_corners.sets.push_back(set.value());
    if (const auto table = bundled_corner_table(tb.pdk); table.ok()) {
      std::vector<diag::Diagnostic> warnings;
      auto merged = merge_user_corners(table.value(), e.user_corners, warnings);
      if (!merged.ok()) {
        return merged.error();
      }
      // M9 R10: names with the supply stimulus's volts, as the run names them.
      auto levels = expand_corner_set(merged.value(), set.value().name, nominal_supply(tb));
      if (!levels.ok()) {
        return levels.error();
      }
    }
    return kDone;
  });
}

Result corners_select(Call& call, const Testbench& tb) {
  if (call.args.size() != 2) {
    return call.usage();
  }
  const auto table = corner_table(tb);
  const std::string name = call.args[1];
  if (!table || table->set(name) == nullptr) {
    return Call::fail(diag::make("SIM-RUNSET-007", "sim corners: unknown corner set " + name));
  }
  return call.edit([&](Testbench&, TestbenchExtras& e) {
    e.corner_set = name;
    return kDone;
  });
}

/// `corners rerun`: a new run set of the levels whose matrix verdict is
/// fail or error (M9 R10: with the testbench's specifications).
Result corners_rerun(Call& call, const Testbench& tb) {
  const auto opts = parse_options(call.args, 1, {}, {"regenerate", "wait"});
  if (!opts || opts->positional.size() != 1) {
    return call.usage();
  }
  const std::size_t k = find_run_set(call.session, opts->positional[0]);
  if (k >= call.session.run_sets.size()) {
    return Call::fail(cmd_codes::kRunSet, "sim corners: no run set " + opts->positional[0]);
  }
  const RunSet old = call.session.run_sets[k];
  if (old.dimensions.size() != 1 || old.dimensions.front().kind != Dimension::Kind::corner) {
    return Call::fail(diag::make("SIM-RUNSET-018", "sim corners rerun: " + old.spec.id + " is not a corner run set"));
  }
  std::vector<CornerLevel> failed;
  for (const std::size_t level : failed_corner_levels(call, old)) {
    failed.push_back(old.dimensions.front().corners[level]);
  }
  if (failed.empty()) {
    return Call::fail(diag::make("SIM-RUNSET-018", "sim corners rerun: no corner of " + old.spec.id + " failed"));
  }
  auto rs = make_run_set(call, tb, {corner_dimension(std::move(failed))});
  if (rs.ok() && !opts->has("regenerate")) {
    rs.value().context.base = old.context.base;  // the stored deck, unless regenerated
  }
  return run_set_result(call, std::move(rs), opts->has("wait"));
}

Result corners_matrix(Call& call) {
  if (call.args.size() != 2) {
    return call.usage();
  }
  const std::size_t k = find_run_set(call.session, call.args[1]);
  if (k >= call.session.run_sets.size()) {
    return Call::fail(cmd_codes::kRunSet, "sim corners: no run set " + call.args[1]);
  }
  // M9 R10: the verdicts use the testbench's specifications (SIMMEAS).
  return corner_matrix_of(call, call.session.run_sets[k]);
}

// --- mc ---

Result mc_show(const Testbench& tb) {
  const auto& mc = extras_of(tb).monte_carlo;
  if (!mc) {
    return Result::success(list_value({}));
  }
  cmd::Value::List pairs{cmd::Value{"mode"},    cmd::Value{std::string{mc_mode_name(mc->mode)}},
                         cmd::Value{"runs"},    cmd::Value{static_cast<std::int64_t>(mc->runs)},
                         cmd::Value{"seed"},    cmd::Value{static_cast<std::int64_t>(mc->base_seed)},
                         cmd::Value{"nominal"}, cmd::Value{mc->nominal ? "on" : "off"},
                         cmd::Value{"failed"},  cmd::Value{mc->exclude_failed ? "exclude" : "fail"}};
  if (mc->stop) {
    pairs.emplace_back("stop");
    pairs.emplace_back(*mc->stop);
  }
  return Result::success(cmd::Value{std::move(pairs)});
}

diag::Outcome<MonteCarloSpec> read_mc(const Args& a) {
  const auto opts = parse_options(a, 1, {"mode", "runs", "seed", "nominal", "stop", "failed"}, {});
  if (!opts || !opts->positional.empty() || opts->get("mode") == nullptr) {
    return usage_of("mc");
  }
  MonteCarloSpec mc;
  const auto mode = Call::keyword(*opts->get("mode"), {"process", "mismatch", "both"});
  const auto nominal = opts->get("nominal") ? Call::keyword(*opts->get("nominal"), {"on", "off"}) : std::optional<std::size_t>{0};
  const auto failed = opts->get("failed") ? Call::keyword(*opts->get("failed"), {"fail", "exclude"}) : std::optional<std::size_t>{0};
  if (!mode || !nominal || !failed) {
    return usage_of("mc");
  }
  mc.mode = static_cast<McMode>(*mode);
  mc.nominal = *nominal == 0;
  mc.exclude_failed = *failed == 1;
  auto runs = count_arg(opts->get("runs"), mc.runs, "runs");
  auto seed = count_arg(opts->get("seed"), mc.base_seed, "seed");
  if (!runs.ok() || !seed.ok()) {
    return !runs.ok() ? runs.error() : seed.error();
  }
  mc.runs = runs.value();
  mc.base_seed = seed.value();
  if (const std::string* stop = opts->get("stop")) {
    auto h = parse_sim_number(*stop);
    if (!h.ok()) {
      return h.error();
    }
    mc.stop = h.value();
  }
  if (auto status = check_monte_carlo(mc); !status.ok()) {
    return status.error();
  }
  return mc;
}

diag::Outcome<StatParameter> read_stat_parameter(const Args& a) {
  const auto opts = parse_options(a, 1, {}, {"mismatch"});
  if (!opts || opts->positional.size() < 3) {
    return usage_of("mc");
  }
  StatParameter p;
  p.name = opts->positional[0];
  const auto dist = Call::keyword(opts->positional[1], {"agauss", "gauss", "aunif", "unif", "limit"});
  if (!dist) {
    return usage_of("mc");
  }
  p.distribution = static_cast<StatParameter::Distribution>(*dist);
  for (std::size_t i = 2; i < opts->positional.size(); ++i) {
    auto v = parse_sim_number(opts->positional[i]);
    if (!v.ok()) {
      return v.error();
    }
    p.arguments.push_back(v.value());
  }
  p.mismatch = opts->has("mismatch");
  if (auto line = stat_parameter_line(p, McMode::both, false); !line.ok()) {
    return line.error();
  }
  return p;
}

Result mc_param(Call& call, const Testbench& tb) {
  const Args& a = call.args;
  if (a.size() == 2 && same_name(a[1], "list")) {
    std::vector<std::string> lines;
    for (const StatParameter& p : extras_of(tb).stat_parameters) {
      auto line = stat_parameter_line(p, McMode::both, false);
      lines.push_back(line.ok() ? line.value() : p.name);
    }
    return Result::success(list_value(lines));
  }
  if (a.size() == 3 && same_name(a[1], "delete")) {
    const std::string name = a[2];
    return call.edit([&](Testbench&, TestbenchExtras& e) -> diag::Status {
      const auto n = std::erase_if(e.stat_parameters, [&](const StatParameter& p) { return p.name == name; });
      return n != 0 ? kDone : diag::make(cmd_codes::kValue, "sim mc: no statistical parameter " + name);
    });
  }
  auto p = read_stat_parameter(a);
  if (!p.ok()) {
    return Call::fail(p.error());
  }
  return call.edit([&](Testbench&, TestbenchExtras& e) {
    std::erase_if(e.stat_parameters, [&](const StatParameter& x) { return x.name == p.value().name; });
    e.stat_parameters.push_back(p.value());
    return kDone;
  });
}

Result mc_seed(Call& call, const Testbench& tb) {
  if (call.args.size() != 2) {
    return call.usage();
  }
  auto k = count_arg(&call.args[1], 0, "index");
  if (!k.ok()) {
    return Call::fail(k.error());
  }
  const auto& mc = extras_of(tb).monte_carlo;
  auto seed = sample_seed(mc ? mc->base_seed : 1U, k.value());
  return seed.ok() ? Result::success(cmd::Value{static_cast<std::int64_t>(seed.value())}) : Call::fail(seed.error());
}

}  // namespace

Result run_corner_set(Call& call, const Testbench& tb, bool wait) {
  auto dim = corner_set_dimension(tb);
  if (!dim.ok()) {
    return Call::fail(dim.error());
  }
  auto rs = make_run_set(call, tb, {std::move(dim.value())});
  if (!rs.ok()) {
    return Call::fail(rs.error());
  }
  auto index = launch(call, std::move(rs.value()), wait);
  if (!index.ok()) {
    return Call::fail(index.error());
  }
  const RunSet& set = call.session.run_sets[index.value()];
  std::vector<std::string> ids;
  for (const PointRecord& r : set.records) {
    ids.push_back(r.job);
  }
  if (wait) {
    if (auto failed = first_unfinished(call, ids)) {
      return *failed;
    }
  }
  return Result::success(list_value(ids));
}

/// `sweep list`: one `<variable> <mode> <levels>` row per dimension.
Result sweep_list(Call& call) {
  auto tb = call.require_testbench();
  if (!tb.ok()) {
    return Call::fail(tb.error());
  }
  std::vector<std::string> rows;
  for (const SweepDefinition& s : extras_of(*tb.value()).sweeps) {
    auto levels = sweep_levels(s, kMaxRunSetPoints);
    rows.push_back(s.variable + " " + sweep_mode_name(s.mode) + " " +
                   std::to_string(levels.ok() ? levels.value().size() : 0));
  }
  return Result::success(list_value(rows));
}

/// `sweep delete <var>` (`var` set) and `sweep clear` (no `var`).
Result sweep_remove(Call& call, std::optional<std::string> var) {
  return call.edit([&](Testbench&, TestbenchExtras& e) -> diag::Status {
    if (!var) {
      e.sweeps.clear();
      return kDone;
    }
    const auto n = std::erase_if(e.sweeps, [&](const SweepDefinition& s) { return same_name(s.variable, *var); });
    return n != 0 ? kDone : diag::make("SIM-RUNSET-004", "Sweep " + *var + " is not a dimension");
  });
}

Result sweep_cmd(Call& call) {
  const Args& a = call.args;
  const auto k = a.empty() ? std::nullopt : Call::keyword(a[0], {"add", "delete", "clear", "list"});
  if (!k || (*k == 1 && a.size() != 2) || (*k >= 2 && a.size() != 1)) {
    return call.usage();
  }
  switch (*k) {
    case 0: return sweep_add(call);
    case 1: return sweep_remove(call, a[1]);
    case 2: return sweep_remove(call, std::nullopt);
    default: return sweep_list(call);
  }
}

Result doe_cmd(Call& call) {
  const Args& a = call.args;
  if (a.size() == 1 && same_name(a[0], "clear")) {
    return call.edit([](Testbench&, TestbenchExtras& e) {
      e.doe.reset();
      return kDone;
    });
  }
  const auto method = a.empty() ? std::nullopt : Call::keyword(a[0], {"full", "oat", "lhs", "random"});
  const auto opts = parse_options(a, 1, {"points", "seed"}, {});
  if (!method || !opts || opts->positional.empty()) {
    return call.usage();
  }
  DoeBlock block;
  block.method = static_cast<DoeBlock::Method>(*method);
  auto points = count_arg(opts->get("points"), 0, "points");
  auto seed = count_arg(opts->get("seed"), 1, "seed");
  if (!points.ok() || !seed.ok()) {
    return Call::fail(!points.ok() ? points.error() : seed.error());
  }
  block.points = points.value();
  block.seed = seed.value();
  for (const std::string& w : opts->positional) {
    auto factor = parse_doe_factor(w);
    if (!factor.ok()) {
      return Call::fail(factor.error());
    }
    block.factors.push_back(std::move(factor.value()));
  }
  if (auto rows = doe_rows(block, kMaxRunSetPoints); !rows.ok()) {
    return Call::fail(rows.error());
  }
  return call.edit([&](Testbench&, TestbenchExtras& e) {
    e.doe = block;
    return kDone;
  });
}

Result runset_run(Call& call) {
  const auto opts = parse_options(call.args, 1, {"keep"}, {"wait"});
  const auto keep = opts && opts->get("keep")
                        ? Call::keyword(*opts->get("keep"), {"all", "failing", "none", "measured"})
                        : std::nullopt;
  if (!opts || !opts->positional.empty() || (opts->get("keep") && !keep)) {
    return call.usage();
  }
  return start_runset(call, opts->has("wait"),
                      keep ? std::optional<Retention>{static_cast<Retention>(*keep)} : std::nullopt);
}

Result runset_status(Call& call) {
  auto rs = run_set_arg(call, 1);
  if (!rs.ok()) {
    return Call::fail(rs.error());
  }
  call.jobs().poll();
  (void)store_run_set_files(call, call.session.run_sets[find_run_set(call.session, rs.value()->spec.id)]);
  return Result::success(run_set_status(*rs.value(), call.jobs()));
}

Result runset_list(Call& call) {
  std::vector<std::string> ids;
  for (const RunSet& rs : call.session.run_sets) {
    if (call.args.size() < 2 || rs.context.testbench == call.args[1]) {
      ids.push_back(rs.spec.id);
    }
  }
  return Result::success(list_value(ids));
}

Result runset_cmd(Call& call) {
  const Args& a = call.args;
  const auto k = a.empty() ? std::nullopt
                           : Call::keyword(a[0], {"run", "status", "pause", "resume", "cancel", "list", "points", "rerun"});
  if (!k) {
    return call.usage();
  }
  switch (*k) {
    case 0: return runset_run(call);
    case 1: return runset_status(call);
    case 2:
    case 3:
    case 4: return runset_control(call, *k - 2);
    case 5: return runset_list(call);
    case 6: return runset_points(call);
    default: return runset_rerun(call);
  }
}

Result corners_cmd(Call& call) {
  auto tb = call.require_testbench();
  if (!tb.ok()) {
    return Call::fail(tb.error());
  }
  const Args& a = call.args;
  const auto k = a.empty() ? std::nullopt
                           : Call::keyword(a[0], {"list", "sets", "select", "define", "set", "run", "rerun", "matrix"});
  if (!k) {
    return call.usage();
  }
  switch (*k) {
    case 0: return corners_list(call, *tb.value());
    case 1: return corners_sets(call, *tb.value());
    case 2: return corners_select(call, *tb.value());
    case 3: return corners_define(call);
    case 4: return corners_set(call);
    case 5: {
      const auto opts = parse_options(a, 1, {}, {"wait"});
      if (!opts || !opts->positional.empty()) {
        return call.usage();
      }
      call.jobs();
      if (call.session.engine == EngineStatus::unavailable) {
        return Call::fail(cmd_codes::kEngine, "simulation engine unavailable: " + call.session.engine_reason);
      }
      auto dim = corner_set_dimension(*tb.value());
      if (!dim.ok()) {
        return Call::fail(dim.error());
      }
      return run_set_result(call, make_run_set(call, *tb.value(), {std::move(dim.value())}), opts->has("wait"));
    }
    case 6: return corners_rerun(call, *tb.value());
    default: return corners_matrix(call);
  }
}

Result mc_cmd(Call& call) {
  auto tb = call.require_testbench();
  if (!tb.ok()) {
    return Call::fail(tb.error());
  }
  const Args& a = call.args;
  if (a.empty()) {
    return mc_show(*tb.value());
  }
  const auto k = Call::keyword(a[0], {"off", "set", "param", "seed", "run"});
  if (!k) {
    return call.usage();
  }
  switch (*k) {
    case 0:
      return a.size() != 1 ? call.usage() : call.edit([](Testbench&, TestbenchExtras& e) {
        e.monte_carlo.reset();
        return kDone;
      });
    case 1: {
      auto mc = read_mc(a);
      if (!mc.ok()) {
        return Call::fail(mc.error());
      }
      return call.edit([&](Testbench&, TestbenchExtras& e) {
        e.monte_carlo = mc.value();
        return kDone;
      });
    }
    case 2: return mc_param(call, *tb.value());
    case 3: return mc_seed(call, *tb.value());
    default: {
      const auto opts = parse_options(a, 1, {}, {"wait"});
      return !opts || !opts->positional.empty() ? call.usage() : start_runset(call, opts->has("wait"));
    }
  }
}

}  // namespace hefesto::sim::cmdimpl
