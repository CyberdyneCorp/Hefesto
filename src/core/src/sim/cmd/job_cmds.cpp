// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Job and result options of `sim` (simulation-command "Subcommand table",
// "Return values and errors in scripts", "Engine subcommand"): run, status,
// pause, resume, cancel, jobs, plots, vectors, vector, measure, export,
// import and engine. A job's results are read from the job manager, or from
// the result store (`<root>/<job>/result.raw`) for stored and imported
// jobs.
//
// Owner: SIMCMD.

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <utility>

#include "hefesto/sim/cmd/codes.hpp"
#include "hefesto/sim/cmd/commands.hpp"
#include "hefesto/sim/deck/spice_text.hpp"
#include "hefesto/sim/meas/import.hpp"
#include "hefesto/sim/result/decimate.hpp"
#include "hefesto/sim/result/raw.hpp"
#include "sim/cmd/sim_command.hpp"

namespace hefesto::sim::cmdimpl {

std::string plot_name(std::span<const Vector> vectors) {
  if (vectors.empty()) {
    return {};
  }
  const std::string scale = ascii_lower(vectors.front().name);
  if (scale == "time") {
    return "tran1";
  }
  if (scale == "frequency") {
    return vectors.size() > 1 && ascii_lower(vectors[1].name).starts_with("onoise") ? "noise1" : "ac1";
  }
  return vectors.front().real.size() <= 1 ? "op1" : "dc1";
}

namespace {

/// A plot name without its trailing number (`tran12` -> `tran`).
std::string plot_type(std::string_view name) {
  const std::size_t end = name.find_last_not_of("0123456789");
  return std::string{name.substr(0, end == std::string_view::npos ? 0 : end + 1)};
}

}  // namespace

std::vector<std::string> result_plot_names(const JobRecord& rec) {
  std::vector<std::string> names;
  std::map<std::string, int, std::less<>> counts;
  for (const std::span<const Vector> vectors : result_plots(rec)) {
    const std::string& engine_name = vectors.front().plot;
    const std::string type = plot_type(engine_name.empty() ? plot_name(vectors) : engine_name);
    names.push_back(type + std::to_string(++counts[type]));
  }
  return names;
}

std::vector<Plot> result_plot_list(const JobRecord& rec) {
  std::vector<Plot> out;
  std::vector<std::string> names = result_plot_names(rec);
  std::size_t index = 0;
  for (const std::span<const Vector> vectors : result_plots(rec)) {
    out.push_back(Plot{std::move(names[index++]), {vectors.begin(), vectors.end()}});
  }
  return out;
}

namespace {

constexpr std::array<const char*, 8> kStateNames{"queued",    "preparing", "loading",  "running",
                                                 "paused",    "completed", "failed",   "cancelled"};

/// Facts of the pinned engine build (the spec's feature table; the version
/// is kEngineVersion, sim_command.hpp). The worker's hello carries the
/// version only; the features stay a constant until it reports them (open
/// item of M9 R4).
constexpr std::string_view kEngineFeatures = "xspice,osdi,klu";
#ifndef HEFESTO_ENGINE_OSDI
#define HEFESTO_ENGINE_OSDI ""
#endif
/// The OSDI modules this build compiles into the engine, sorted and comma-
/// separated (sources.cmake: the modules of HEFESTO_NGSPICE_OSDI_DIR; empty
/// without them). Decision row R14-SIM-1.
constexpr std::string_view kEngineOsdi = HEFESTO_ENGINE_OSDI;
constexpr bool kIpad = kPlatformResultBudget == kIpadResultBudget;

std::string state_name(JobState s) {
  return kStateNames[static_cast<std::size_t>(s)];
}

bool is_final(JobState s) {
  return s == JobState::completed || s == JobState::failed || s == JobState::cancelled;
}

diag::Diagnostic no_job(const std::string& id) {
  return diag::make(cmd_codes::kNoJob, "sim: no job " + id);
}

/// The plots of a job, oldest first (M9 R13: every plot of the run): the
/// manager's record, else the stored raw file.
diag::Outcome<std::vector<Plot>> job_plots(Call& call, const std::string& id) {
  if (const JobRecord* rec = call.jobs().record(id)) {
    std::vector<Plot> plots = result_plot_list(*rec);
    if (plots.empty()) {
      return diag::make(cmd_codes::kNoJob, "sim: job " + id + " has no results (" + state_name(rec->job.state) + ")");
    }
    return plots;
  }
  ResultStore& store = call.results();
  const platform::Path path = store.root / id / "result.raw";
  if (!is_safe_job_id(id) || !store.files->exists(path)) {
    return no_job(id);
  }
  return store.read_raw_plots(path);
}

/// The plot named `plot` of a job; without a name its last plot (the plot
/// ngspice's run leaves current).
diag::Outcome<Plot> named_plot(Call& call, const std::string& id, const std::string& plot) {
  auto plots = job_plots(call, id);
  if (!plots.ok()) {
    return plots.error();
  }
  if (plot.empty()) {
    return std::move(plots.value().back());
  }
  for (Plot& p : plots.value()) {
    if (ascii_lower(p.name) == ascii_lower(plot)) {
      return std::move(p);
    }
  }
  return diag::make(cmd_codes::kNoJob, "sim: job " + id + " has no plot " + plot);
}

const Vector* find_vector(const Plot& plot, std::string_view name) {
  const std::string key = ascii_lower(name);
  for (const Vector& v : plot.vectors) {
    if (ascii_lower(display_name(v)) == key || ascii_lower(v.name) == key) {
      return &v;
    }
  }
  return nullptr;
}

/// M9 R11 (R11-SIM-1): the `Title:` of an exported raw file, from the first
/// line of the job's stored deck (`<root>/<job>/deck.spice`) as raw_title
/// gives it in the session's mode; the job id for a job without a stored
/// deck (an import).
std::string export_title(Call& call, const std::string& id) {
  ResultStore& store = call.results();
  if (!is_safe_job_id(id)) {
    return id;
  }
  constexpr std::size_t kTitleBytes = 65536;  // "Deck delivery" cuts the title line there
  auto deck = store.files->read_at_most(store.root / id / "deck.spice", kTitleBytes);
  if (!deck.ok() || deck.value().empty()) {
    return id;
  }
  const std::string& text = deck.value();
  const std::string line = text.substr(0, text.find('\n'));
  return raw_title(line, call.ctx.project().compat.magic_compat);
}

/// M9 R11 (R11-SIM-2): ngspice's grid type of a plot's scale: 3 (a
/// logarithmic scale, which ngspice sets for an `ac` or `noise` sweep by
/// `dec` or `oct`) for a `frequency` scale of at least 3 positive points
/// whose successive ratios agree within 1e-9, else 0. A job keeps no
/// analysis card, so the scale's values decide.
int frequency_grid(const Plot& plot) {
  if (plot.vectors.empty() || ascii_lower(plot.vectors.front().name) != "frequency") {
    return 0;
  }
  const std::vector<double>& f = plot.vectors.front().real;
  if (f.size() < 3 || f[0] <= 0.0) {
    return 0;
  }
  const double ratio = f[1] / f[0];
  for (std::size_t i = 2; i < f.size(); ++i) {
    if (ratio <= 1.0 || std::abs(f[i] / f[i - 1] - ratio) > 1e-9 * ratio) {
      return 0;
    }
  }
  return 3;
}

/// The job's own diagnostic for `sim: job <id> <state>: <diagnostic>`.
std::string job_diagnostic(const JobRecord& rec) {
  if (rec.first_error) {
    return *rec.first_error;
  }
  return rec.diagnostics.empty() ? std::string{"no diagnostic"} : rec.diagnostics.front().text;
}

/// "Import of ngspice measure statements" (M9 R13, row R13-SIM-1): the
/// `.meas` statements and `.control` `meas` commands of the deck a run
/// regenerated become the current testbench's imported measurements (the
/// earlier imported ones are replaced; a user measurement of the same name
/// wins). An unchanged list is left alone, so a run adds no undo step when
/// the statements did not change. The warnings of forms Hefesto does not map
/// (SIM-MEAS-005) go to `warnings`.
void import_deck_measurements(Call& call, const PreparedDeck& deck, std::vector<diag::Diagnostic>& warnings) {
  MeasImport imported = import_measure_statements(deck.lines);
  warnings.insert(warnings.end(), imported.warnings.begin(), imported.warnings.end());
  const auto current = call.require_testbench();
  if (!current.ok()) {
    return;
  }
  const Testbench* tb = current.value();
  std::vector<Measurement> merged = merge_imported(extras_of(*tb).measurements, imported.measurements);
  if (merged == extras_of(*tb).measurements) {
    return;
  }
  (void)call.edit([&](Testbench&, TestbenchExtras& e) {
    e.measurements = std::move(merged);
    return diag::Status{diag::Done{}};
  });
}

}  // namespace

diag::Outcome<JobId> submit_deck(Call& call, const Testbench& tb, PreparedDeck deck) {
  PreparedDeck kept = deck;
  auto id = call.jobs().submit(std::move(deck), JobOptions{tb.name, tb.corner.empty() ? "default" : tb.corner,
                                                           std::nullopt, 1, layout_dut(tb)});
  if (!id.ok()) {
    return id;
  }
  call.remember_job(id.value());
  // M9 R7 fix pass: stored when it ends, with or without -wait (job.json too).
  keep_for_store(call.ctx, call.session, id.value(), std::move(kept));
  call.jobs().poll();
  store_finished_jobs(call.ctx, call.session);
  return id;
}

namespace {

Result run_single(Call& call, const Testbench& base, const std::optional<std::string>& corner, bool wait) {
  Testbench tb = base;
  if (corner) {
    tb.corner = *corner;
  }
  auto deck = call.prepare_deck(tb);
  if (!deck.ok()) {
    return Call::fail(deck.error());
  }
  std::vector<diag::Diagnostic> warnings;
  import_deck_measurements(call, deck.value(), warnings);  // `base` may be replaced from here on
  auto id = submit_deck(call, tb, std::move(deck.value()));
  if (!id.ok()) {
    return Call::fail(id.error());
  }
  if (wait) {
    call.wait_for({id.value()});
    store_finished_jobs(call.ctx, call.session);
    if (auto failed = first_unfinished(call, {id.value()})) {
      return *failed;
    }
  }
  Result result = Result::success(list_value({id.value()}));
  result.diagnostics = std::move(warnings);
  return result;
}

std::vector<JobId> target_jobs(Call& call, const std::string& word) {
  if (word != "all") {
    return {word};
  }
  std::vector<JobId> out;
  for (const JobId& id : call.jobs().ids()) {
    if (const auto s = call.jobs().state(id); s && !is_final(*s)) {
      out.push_back(id);
    }
  }
  return out;
}

cmd::Value status_value(const JobRecord& rec) {
  const double progress = rec.job.state == JobState::completed ? 1.0 : rec.progress;
  return cmd::Value{cmd::Value::List{cmd::Value{state_name(rec.job.state)}, cmd::Value{progress}}};
}

Result engine_workers(Call& call) {
  JobManager& jobs = call.jobs();
  if (call.args.size() == 1) {
    return Result::success(cmd::Value{static_cast<std::int64_t>(jobs.workers())});
  }
  auto n = parse_sim_number(call.args[1]);
  if (!n.ok()) {
    return Call::fail(n.error());
  }
  const double v = n.value();
  if (v != std::floor(v) || v < 1.0 || v > 4096.0) {
    return Call::fail(cmd_codes::kEngine, "sim engine workers: the count must be a whole number of at least 1");
  }
  if (kIpad && v != 1.0) {
    return Call::fail(cmd_codes::kEngine, "sim engine workers: only 1 engine is available on this platform");
  }
  if (auto status = jobs.set_user_limit(static_cast<std::uint32_t>(v)); !status.ok()) {
    return Call::fail(status.error());
  }
  return Result::success();
}

// M9 R15 (row R15-SIM-2): `engine kill` returns the armed run-set point
// (empty when none), `engine kill <point>` arms the one-shot worker kill of
// JobManager::arm_worker_kill and `engine kill off` disarms it.
Result engine_kill(Call& call) {
  JobManager& jobs = call.jobs();
  if (call.args.size() == 1) {
    const std::optional<std::size_t> armed = jobs.armed_worker_kill();
    return Result::success(armed ? cmd::Value{static_cast<std::int64_t>(*armed)} : cmd::Value{""});
  }
  if (call.args[1] == "off") {
    jobs.arm_worker_kill(std::nullopt);
    return Result::success();
  }
  auto n = parse_sim_number(call.args[1]);
  if (!n.ok()) {
    return Call::fail(n.error());
  }
  const double v = n.value();
  if (v != std::floor(v) || v < 0.0 || v > static_cast<double>(std::numeric_limits<std::uint32_t>::max())) {
    return Call::fail(cmd_codes::kEngine, "sim engine kill: the point must be a whole number of at least 0");
  }
  if (kIpad) {
    return Call::fail(cmd_codes::kEngine, "sim engine kill: the engine has no worker process on this platform");
  }
  jobs.arm_worker_kill(static_cast<std::size_t>(v));
  return Result::success();
}

Result engine_info(Call& call) {
  JobManager& jobs = call.jobs();
  std::string states;
  const std::size_t busy = jobs.active();
  for (std::size_t i = 0; i < jobs.workers(); ++i) {
    states += (i == 0 ? "" : ",") + std::string{i < busy ? "running" : "idle"};
  }
  if (call.session.engine == EngineStatus::unavailable) {
    states = "unavailable";
  }
  const cmd::Value::List pairs{
      cmd::Value{"version"},  cmd::Value{std::string{kEngineVersion}},
      cmd::Value{"mode"},     cmd::Value{kIpad ? "in-process" : "worker"},
      cmd::Value{"workers"},  cmd::Value{static_cast<std::int64_t>(jobs.workers())},
      cmd::Value{"state"},    cmd::Value{states},
      cmd::Value{"features"}, cmd::Value{std::string{kEngineFeatures}},
      cmd::Value{"osdi"},     cmd::Value{std::string{kEngineOsdi}}};
  return Result::success(cmd::Value{pairs});
}

}  // namespace

std::optional<Result> first_unfinished(Call& call, const std::vector<JobId>& ids) {
  for (const JobId& id : ids) {
    const JobRecord* rec = call.jobs().record(id);
    if (rec != nullptr && rec->job.state != JobState::completed) {
      return Call::fail(cmd_codes::kJobFailed,
                        "sim: job " + id + " " + state_name(rec->job.state) + ": " + job_diagnostic(*rec));
    }
  }
  return std::nullopt;
}

Result run_cmd(Call& call) {
  const auto opts = parse_options(call.args, 0, {"corner"}, {"all", "wait"});
  if (!opts || !opts->positional.empty() || (opts->has("all") && opts->get("corner") != nullptr)) {
    return call.usage();
  }
  auto tb = call.require_testbench();
  if (!tb.ok()) {
    return Call::fail(tb.error());
  }
  call.jobs();
  if (call.session.engine == EngineStatus::unavailable) {
    return Call::fail(cmd_codes::kEngine, "simulation engine unavailable: " + call.session.engine_reason);
  }
  const bool wait = opts->has("wait");
  if (opts->has("all")) {
    return run_corner_set(call, *tb.value(), wait);
  }
  const std::string* corner = opts->get("corner");
  return run_single(call, *tb.value(), corner ? std::optional<std::string>{*corner} : std::nullopt, wait);
}

Result status_cmd(Call& call) {
  JobManager& jobs = call.jobs();
  if (call.args.size() > 1) {
    return call.usage();
  }
  if (call.args.size() == 1) {
    const JobRecord* rec = jobs.record(call.args[0]);
    if (rec != nullptr) {
      return Result::success(status_value(*rec));
    }
    // A stored job (an earlier session's or an import) is completed.
    auto plots = job_plots(call, call.args[0]);
    return plots.ok() ? Result::success(cmd::Value{cmd::Value::List{cmd::Value{"completed"}, cmd::Value{1.0}}})
                      : Call::fail(plots.error());
  }
  cmd::Value::List rows;
  for (const JobId& id : jobs.ids()) {
    const JobRecord* rec = jobs.record(id);
    if (rec != nullptr && !is_final(rec->job.state)) {
      auto row = std::get<cmd::Value::List>(status_value(*rec).data());
      row.insert(row.begin(), cmd::Value{id});
      rows.emplace_back(std::move(row));
    }
  }
  return Result::success(cmd::Value{std::move(rows)});
}

Result job_control_cmd(Call& call) {
  if (call.args.size() != 1) {
    return call.usage();
  }
  JobManager& jobs = call.jobs();
  for (const JobId& id : target_jobs(call, call.args[0])) {
    diag::Status status = call.option == "pause"    ? jobs.pause(id)
                          : call.option == "resume" ? jobs.resume(id)
                                                    : jobs.cancel(id);
    if (!status.ok()) {
      return Call::fail(status.error());
    }
  }
  jobs.poll();
  return Result::success();
}

Result jobs_cmd(Call& call) {
  if (call.args.size() > 1) {
    return call.usage();
  }
  std::vector<std::string> out;
  const auto& stored = call.session.stored_jobs;
  for (auto it = stored.rbegin(); it != stored.rend(); ++it) {
    const JobRecord* rec = call.jobs().record(*it);
    if (call.args.empty() || (rec != nullptr && rec->options.testbench == call.args[0])) {
      out.push_back(*it);
    }
  }
  return Result::success(list_value(out));
}

Result plots_cmd(Call& call) {
  if (call.args.size() != 1) {
    return call.usage();
  }
  auto plots = job_plots(call, call.args[0]);
  if (!plots.ok()) {
    return Call::fail(plots.error());
  }
  std::vector<std::string> names;
  for (const Plot& plot : plots.value()) {
    names.push_back(plot.name);
  }
  return Result::success(list_value(names));
}

Result vectors_cmd(Call& call) {
  if (call.args.size() != 2) {
    return call.usage();
  }
  auto plot = named_plot(call, call.args[0], call.args[1]);
  if (!plot.ok()) {
    return Call::fail(plot.error());
  }
  std::vector<std::string> names;
  for (const Vector& v : plot.value().vectors) {
    names.push_back(display_name(v));
  }
  return Result::success(list_value(names));
}

namespace {

/// The values of `v` in `mode` (an index into re, im, mag, db, phase).
std::vector<double> mode_values(const Vector& v, std::size_t mode) {
  std::vector<double> out;
  out.reserve(v.real.size());
  for (std::size_t i = 0; i < v.real.size(); ++i) {
    const double re = v.real[i];
    const double im = v.complex && i < v.imag.size() ? v.imag[i] : 0.0;
    const double mag = std::hypot(re, im);
    const std::array<double, 5> forms{re, im, v.complex ? mag : re, 20.0 * std::log10(mag),
                                      std::atan2(im, re) * 180.0 / 3.14159265358979323846};
    out.push_back(forms[mode]);
  }
  return out;
}

/// `-columns <n>`: a whole number from 1 to kMaxVectorColumns.
diag::Outcome<std::size_t> vector_columns(const std::string& word) {
  auto n = parse_sim_number(word);
  if (!n.ok()) {
    return n.error();
  }
  const double v = n.value();
  if (v != std::floor(v) || v < 1.0 || v > static_cast<double>(kMaxVectorColumns)) {
    return diag::make(cmd_codes::kBadNumber, "sim vector: -columns must be a whole number from 1 to " +
                                                 std::to_string(kMaxVectorColumns));
  }
  return static_cast<std::size_t>(v);
}

/// M9 (SIM-UI-03, task 17.2): `y` over the plot's whole scale `x` as the
/// waveform viewer draws it in a panel `columns` pixels wide (decimate,
/// over the range `sim view fit` gives): one `{column lo hi}` triple per
/// pixel column that holds samples when decimated, else one per sample
/// (lo = hi = the sample).
cmd::Value column_value(const std::vector<double>& x, const std::vector<double>& y, std::size_t columns) {
  cmd::Value::List out;
  if (x.empty()) {
    return cmd::Value{std::move(out)};
  }
  const auto [lo, hi] = std::minmax_element(x.begin(), x.end());
  const double x0 = *lo;
  const double x1 = *hi > *lo ? *hi : *lo + 1.0;
  const TraceDrawing d = decimate(x, y, x0, x1, columns);
  const auto triple = [](std::size_t column, double a, double b) {
    return cmd::Value{cmd::Value::List{cmd::Value{static_cast<std::int64_t>(column)}, cmd::Value{a}, cmd::Value{b}}};
  };
  for (const ColumnSpan& s : d.spans) {
    out.push_back(triple(s.column, s.lo, s.hi));
  }
  for (const auto& [px, py] : d.points) {
    out.push_back(triple(pixel_column(px, x0, x1, columns), py, py));
  }
  return cmd::Value{std::move(out)};
}

}  // namespace

Result vector_cmd(Call& call) {
  const auto opts = parse_options(call.args, 0, {"mode", "columns"}, {});
  if (!opts || opts->positional.size() != 3) {
    return call.usage();
  }
  const auto& w = opts->positional;
  auto plot = named_plot(call, w[0], w[1]);
  if (!plot.ok()) {
    return Call::fail(plot.error());
  }
  const Vector* v = find_vector(plot.value(), w[2]);
  if (v == nullptr) {
    return Call::fail(cmd_codes::kNoJob, "sim: plot " + w[1] + " has no vector " + w[2]);
  }
  std::size_t mode = 2;  // mag
  if (const std::string* m = opts->get("mode")) {
    const auto k = Call::keyword(*m, {"re", "im", "mag", "db", "phase"});
    if (!k) {
      return Call::fail(diag::make(cmd_codes::kValue, "sim vector: bad mode \"" + *m + "\""));
    }
    mode = *k;
  }
  std::vector<double> values = mode_values(*v, mode);
  if (const std::string* c = opts->get("columns")) {
    const auto columns = vector_columns(*c);
    if (!columns.ok()) {
      return Call::fail(columns.error());
    }
    return Result::success(column_value(plot.value().vectors.front().real, values, columns.value()));
  }
  cmd::Value::List list(values.begin(), values.end());
  return Result::success(cmd::Value{std::move(list)});
}

Result measure_cmd(Call& call) {
  if (call.args.size() < 4) {
    return call.usage();
  }
  const Args& a = call.args;
  auto plot = named_plot(call, a[0], a[1]);
  if (!plot.ok()) {
    return Call::fail(plot.error());
  }
  WaveformMeasure m;
  m.function = ascii_lower(a[2]);
  m.vector = a[3];
  for (std::size_t i = 4; i < a.size(); ++i) {
    auto v = parse_sim_number(a[i]);
    if (v.ok()) {
      m.arguments.push_back(v.value());
    } else if (m.function == "delay" && !m.target) {
      m.target = a[i];  // `delay`'s target vector
    } else {
      return Call::fail(v.error());
    }
  }
  auto value = call.results().measure_waveform(plot.value(), m);
  return value.ok() ? Result::success(cmd::Value{value.value()}) : Call::fail(value.error());
}

/// `sim export -format raw|rawascii`: each plot as ngspice's `write` gives
/// it (M9 R11, R11-SIM-2: its plot name, its vectors in ngspice's order and
/// its scale's grid type), one after the other as ngspice's `write` with
/// `appendwrite` (M9 R13).
diag::Outcome<std::string> export_raw_text(std::vector<Plot> plots, RawWriteOptions raw) {
  raw.ngspice_plot_names = true;
  std::string text;
  for (Plot& plot : plots) {
    raw.scale_grid = frequency_grid(plot);
    sort_ngspice_order(plot.vectors);
    auto one = render_raw({plot}, raw);
    if (!one.ok()) {
      return one;
    }
    text += one.value();
  }
  return text;
}

/// The text `sim export` writes: CSV of the chosen plot (the last without
/// `-plot`), or a raw file of the chosen plot (every plot without `-plot`).
diag::Outcome<std::string> export_text(Call& call, const Options& opts, std::size_t kind) {
  const auto& w = opts.positional;
  const std::string* chosen = opts.get("plot");
  if (kind == 2) {
    auto plot = named_plot(call, w[0], chosen != nullptr ? *chosen : std::string{});
    if (!plot.ok()) {
      return plot.error();
    }
    CsvOptions csv;
    csv.dbphase = opts.get("mode") != nullptr && ascii_lower(*opts.get("mode")) == "dbphase";
    csv.vectors.assign(w.begin() + 2, w.end());
    return render_csv(plot.value(), csv);
  }
  RawWriteOptions raw;
  raw.binary = kind == 0;
  raw.title = export_title(call, w[0]);
  raw.unpadded = opts.has("unpadded");
  if (chosen != nullptr) {
    auto plot = named_plot(call, w[0], *chosen);
    return plot.ok() ? export_raw_text({std::move(plot.value())}, raw) : diag::Outcome<std::string>{plot.error()};
  }
  auto plots = job_plots(call, w[0]);
  return plots.ok() ? export_raw_text(std::move(plots.value()), raw) : diag::Outcome<std::string>{plots.error()};
}

Result export_cmd(Call& call) {
  const auto opts = parse_options(call.args, 0, {"format", "plot", "mode"}, {"unpadded"});
  if (!opts || opts->positional.size() < 2) {
    return call.usage();
  }
  const auto& w = opts->positional;
  const std::string* format = opts->get("format");
  const auto kind = format ? Call::keyword(*format, {"raw", "rawascii", "csv"}) : std::optional<std::size_t>{0};
  if (!kind) {
    return Call::fail(diag::make(cmd_codes::kValue, "sim export: bad format \"" + *format + "\""));
  }
  const diag::Outcome<std::string> text = export_text(call, *opts, *kind);
  if (!text.ok()) {
    return Call::fail(text.error());
  }
  if (auto status = call.ctx.services().files.write_atomic(w[1], text.value()); !status.ok()) {
    return Call::fail(cmd_codes::kStore, "sim export: cannot write " + w[1] + ": " + status.error().text);
  }
  return Result::success();
}

Result import_cmd(Call& call) {
  const auto opts = parse_options(call.args, 0, {"cell"}, {});
  if (!opts || opts->positional.size() != 1) {
    return call.usage();
  }
  ResultStore& store = call.results();
  auto plot = store.read_raw(opts->positional[0]);
  if (!plot.ok()) {
    return Call::fail(plot.error());
  }
  const auto taken = [&](std::string_view id) {
    return call.jobs().record(std::string{id}) != nullptr || store.files->exists(store.root / std::string{id});
  };
  const std::string base = make_run_set_id(call.ctx.services().clock.wall_now(), "import", {});
  std::string id = base.substr(0, base.size() - 3);  // `<date>-<time>-import`
  const std::string stem = id;
  for (int n = 2; taken(id); ++n) {
    id = stem + "-" + std::to_string(n);
  }
  if (auto status = store.write_raw(id, plot.value()); !status.ok()) {
    return Call::fail(status.error());
  }
  call.remember_job(id);
  return Result::success(cmd::Value{id});
}

Result engine_cmd(Call& call) {
  const Args& a = call.args;
  if (a.empty()) {
    return engine_info(call);
  }
  const auto k = Call::keyword(a[0], {"workers", "reset", "kill"});
  if (!k || a.size() > (*k == 1 ? 1U : 2U)) {
    return call.usage();
  }
  if (*k == 0) {
    return engine_workers(call);
  }
  if (*k == 2) {
    return engine_kill(call);
  }
  auto status = call.jobs().reset_engines();
  return status.ok() ? Result::success() : Call::fail(status.error());
}

}  // namespace hefesto::sim::cmdimpl

namespace hefesto::sim {

diag::Outcome<JobId> submit_testbench(cmd::CommandContext& ctx, editor::EditorState& editor, const Testbench& tb,
                                      const DutPostProcessor& dut) {
  cmdimpl::Call call{ctx, editor, "run", {}};
  call.jobs();
  if (call.session.engine == EngineStatus::unavailable) {
    return diag::make(cmd_codes::kEngine, "simulation engine unavailable: " + call.session.engine_reason);
  }
  auto deck = call.prepare_deck(tb, dut);
  if (!deck.ok()) {
    return deck.error();
  }
  return cmdimpl::submit_deck(call, tb, std::move(deck.value()));
}

JobState wait_for_job(cmd::CommandContext& ctx, Session& session, const JobId& id,
                      const std::function<bool()>& waiting) {
  bool asked = false;
  for (auto state = session.jobs.state(id); state; state = session.jobs.state(id)) {
    if (*state == JobState::completed || *state == JobState::failed || *state == JobState::cancelled) {
      store_finished_jobs(ctx, session);
      return *state;
    }
    if (!asked && waiting && !waiting()) {
      asked = true;
      (void)session.jobs.cancel(id);
    }
    session.jobs.poll_for(std::chrono::milliseconds(5));
  }
  return JobState::failed;
}

}  // namespace hefesto::sim
