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
#include <cmath>
#include <string>
#include <utility>

#include "hefesto/sim/cmd/codes.hpp"
#include "hefesto/sim/cmd/commands.hpp"
#include "hefesto/sim/deck/spice_text.hpp"
#include "hefesto/sim/result/raw.hpp"
#include "sim/cmd/sim_command.hpp"

namespace hefesto::sim::cmdimpl {

namespace {

constexpr std::array<const char*, 8> kStateNames{"queued",    "preparing", "loading",  "running",
                                                 "paused",    "completed", "failed",   "cancelled"};

/// Facts of the pinned engine build (third_party/ngspice/pin.json, the
/// manifest's `<release>-hefesto<n>` and the spec's feature table). The
/// worker's hello carries the version only; these stay constants until it
/// reports its features (open item of M9 R4).
constexpr std::string_view kEngineVersion = "47-hefesto2";
constexpr std::string_view kEngineFeatures = "xspice,osdi,klu";
constexpr std::string_view kEngineOsdi = "psp103_nqs,r3_cmc,mosvar";
constexpr bool kIpad = kPlatformResultBudget == kIpadResultBudget;

std::string state_name(JobState s) {
  return kStateNames[static_cast<std::size_t>(s)];
}

bool is_final(JobState s) {
  return s == JobState::completed || s == JobState::failed || s == JobState::cancelled;
}

/// The plot name of a job's vectors: the analysis named by its scale.
std::string plot_name(const std::vector<Vector>& vectors) {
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

diag::Diagnostic no_job(const std::string& id) {
  return diag::make(cmd_codes::kNoJob, "sim: no job " + id);
}

/// The result of a job: the manager's record, else the stored raw file.
diag::Outcome<Plot> job_plot(Call& call, const std::string& id) {
  if (const JobRecord* rec = call.jobs().record(id)) {
    if (rec->vectors.empty()) {
      return diag::make(cmd_codes::kNoJob, "sim: job " + id + " has no results (" + state_name(rec->job.state) + ")");
    }
    return Plot{plot_name(rec->vectors), rec->vectors};
  }
  ResultStore& store = call.results();
  const platform::Path path = store.root / id / "result.raw";
  if (!is_safe_job_id(id) || !store.files->exists(path)) {
    return no_job(id);
  }
  return store.read_raw(path);
}

diag::Outcome<Plot> named_plot(Call& call, const std::string& id, const std::string& plot) {
  auto p = job_plot(call, id);
  if (!p.ok()) {
    return p;
  }
  if (!plot.empty() && ascii_lower(p.value().name) != ascii_lower(plot)) {
    return diag::make(cmd_codes::kNoJob, "sim: job " + id + " has no plot " + plot);
  }
  return p;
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

/// The job's own diagnostic for `sim: job <id> <state>: <diagnostic>`.
std::string job_diagnostic(const JobRecord& rec) {
  if (rec.first_error) {
    return *rec.first_error;
  }
  return rec.diagnostics.empty() ? std::string{"no diagnostic"} : rec.diagnostics.front().text;
}

/// Writes result.raw, log.txt and deck.spice of a final job (Result
/// storage); failures to write are reported, not fatal to the job.
void store_job(Call& call, const JobId& id, const PreparedDeck& deck) {
  const JobRecord* rec = call.jobs().record(id);
  if (rec == nullptr) {
    return;
  }
  ResultStore& store = call.results();
  const platform::Path folder = store.root / id;
  (void)store.files->create_directories(folder);
  std::string log;
  for (const LogLine& line : rec->log) {
    log += (line.error ? "E " : "O ") + line.text + "\n";
  }
  std::string text;
  for (const std::string& line : deck.lines) {
    text += line + "\n";
  }
  bool ok = store.files->write_atomic(folder / "log.txt", log).ok();
  ok = store.files->write_atomic(folder / "deck.spice", text).ok() && ok;
  if (!rec->vectors.empty()) {
    ok = store.write_raw(id, Plot{plot_name(rec->vectors), rec->vectors}).ok() && ok;
  }
  if (!ok) {
    call.ctx.emit(diag::make(cmd_codes::kStoreWarning, "sim: the results of job " + id + " could not be stored in " +
                                                    folder.string()));
  }
}


Result run_single(Call& call, const Testbench& base, const std::optional<std::string>& corner, bool wait) {
  Testbench tb = base;
  if (corner) {
    tb.corner = *corner;
  }
  auto deck = call.prepare_deck(tb);
  if (!deck.ok()) {
    return Call::fail(deck.error());
  }
  const PreparedDeck kept = deck.value();
  auto id = call.jobs().submit(std::move(deck.value()), JobOptions{tb.name, tb.corner.empty() ? "default" : tb.corner,
                                                                   std::nullopt, 1, layout_dut(tb)});
  if (!id.ok()) {
    return Call::fail(id.error());
  }
  call.remember_job(id.value());
  call.jobs().poll();
  if (wait) {
    call.wait_for({id.value()});
    store_job(call, id.value(), kept);
    if (auto failed = first_unfinished(call, {id.value()})) {
      return *failed;
    }
  }
  return Result::success(list_value({id.value()}));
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
    auto plot = job_plot(call, call.args[0]);
    return plot.ok() ? Result::success(cmd::Value{cmd::Value::List{cmd::Value{"completed"}, cmd::Value{1.0}}})
                     : Call::fail(plot.error());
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
  auto plot = job_plot(call, call.args[0]);
  return plot.ok() ? Result::success(list_value({plot.value().name})) : Call::fail(plot.error());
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

Result vector_cmd(Call& call) {
  const auto opts = parse_options(call.args, 0, {"mode"}, {});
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
  cmd::Value::List values;
  for (std::size_t i = 0; i < v->real.size(); ++i) {
    const double re = v->real[i];
    const double im = v->complex && i < v->imag.size() ? v->imag[i] : 0.0;
    const double mag = std::hypot(re, im);
    const std::array<double, 5> forms{re, im, v->complex ? mag : re, 20.0 * std::log10(mag),
                                      std::atan2(im, re) * 180.0 / 3.14159265358979323846};
    values.emplace_back(forms[mode]);
  }
  return Result::success(cmd::Value{std::move(values)});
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

Result export_cmd(Call& call) {
  const auto opts = parse_options(call.args, 0, {"format", "plot", "mode"}, {});
  if (!opts || opts->positional.size() < 2) {
    return call.usage();
  }
  const auto& w = opts->positional;
  auto plot = named_plot(call, w[0], opts->get("plot") ? *opts->get("plot") : std::string{});
  if (!plot.ok()) {
    return Call::fail(plot.error());
  }
  const std::string* format = opts->get("format");
  const auto kind = format ? Call::keyword(*format, {"raw", "rawascii", "csv"}) : std::optional<std::size_t>{0};
  if (!kind) {
    return Call::fail(diag::make(cmd_codes::kValue, "sim export: bad format \"" + *format + "\""));
  }
  diag::Outcome<std::string> text = std::string{};
  if (*kind == 2) {
    CsvOptions csv;
    csv.dbphase = opts->get("mode") != nullptr && ascii_lower(*opts->get("mode")) == "dbphase";
    csv.vectors.assign(w.begin() + 2, w.end());
    text = render_csv(plot.value(), csv);
  } else {
    RawWriteOptions raw;
    raw.binary = *kind == 0;
    raw.title = w[0];
    text = render_raw({plot.value()}, raw);
  }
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
  const auto k = Call::keyword(a[0], {"workers", "reset"});
  if (!k || (*k == 0 && a.size() > 2) || (*k == 1 && a.size() != 1)) {
    return call.usage();
  }
  if (*k == 0) {
    return engine_workers(call);
  }
  auto status = call.jobs().reset_engines();
  return status.ok() ? Result::success() : Call::fail(status.error());
}

}  // namespace hefesto::sim::cmdimpl
