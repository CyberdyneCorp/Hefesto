// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The session's job manager and the job store of the `sim` command, shared
// with `schematic simulate` (commands.hpp: job_manager, result_store,
// store_job; simulation-analyses-and-results "Result storage").
//
// Added in M9 R7 (SIMCORE, tasks 13.3 and 14.1): moved out of
// sim_command.cpp and job_cmds.cpp, with job.json added. Owner: SIMCMD.

#include <algorithm>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "hefesto/cmd/context.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/sim/cmd/codes.hpp"
#include "hefesto/sim/cmd/commands.hpp"
#include "hefesto/sim/engine/pool.hpp"
#include "hefesto/sim/result/job_json.hpp"
#include "hefesto/sim/result/raw.hpp"
#include "hefesto/sim/result/raw_stream.hpp"
#include "hefesto/sim/session.hpp"
#include "hefesto/version.hpp"
#include "sim/cmd/sim_command.hpp"

namespace hefesto::sim {

namespace {

/// The pool inputs of this host (Q-SIMADV-13): the cores the standard
/// library reports. No platform service reports the physical memory yet, so
/// the memory term is left out (job_budget 0; open item of M9 R4).
PoolInputs host_pool() {
  PoolInputs pool;
  pool.physical_cores = std::max(1U, std::thread::hardware_concurrency());
  pool.job_budget = 0;
  return pool;
}

std::string state_text(JobState state) {
  switch (state) {
    case JobState::completed: return "completed";
    case JobState::failed: return "failed";
    case JobState::cancelled: return "cancelled";
    default: return "running";  // store_job is called for final jobs
  }
}

/// The deck's title without its leading `*` and blanks.
std::string deck_title(const PreparedDeck& deck) {
  if (deck.lines.empty()) {
    return {};
  }
  const std::string& line = deck.lines.front();
  const std::size_t at = line.find_first_not_of("* \t");
  return at == std::string::npos ? std::string{} : line.substr(at);
}

/// The job's plots as job.json lists them: names and types, no data.
std::vector<Plot> plot_headers(const JobRecord& rec) {
  std::vector<Plot> plots;
  std::size_t index = 0;
  std::vector<std::string> names = cmdimpl::result_plot_names(rec);
  for (const std::span<const Vector> vectors : result_plots(rec)) {
    Plot& plot = plots.emplace_back(Plot{std::move(names[index++]), {}});
    for (const Vector& v : vectors) {
      plot.vectors.push_back(Vector{v.name, v.type, v.complex, {}, {}});
    }
  }
  return plots;
}

JobMetadata metadata(const JobRecord& rec, const PreparedDeck& deck) {
  JobMetadata m;
  m.id = rec.job.id;
  m.testbench = rec.options.testbench;
  m.corner = rec.options.corner;
  m.state = state_text(rec.job.state);
  m.partial = rec.partial;
  m.deck_sha256 = deck.sha256;
  m.pdk = deck.descriptor.pdk;
  m.pdk_version = deck.descriptor.version;
  m.engine_version = std::string{cmdimpl::kEngineVersion};
  m.hefesto_version = std::string{version()};
  m.platform = std::string{host_platform()};
  m.started = rec.started;
  m.finished = rec.finished;
  m.title = deck_title(deck);
  m.plots = plot_headers(rec);
  m.net_map = &deck.names;
  return m;
}

std::string text_of(const std::vector<std::string>& lines) {
  std::string text;
  for (const std::string& line : lines) {
    text += line + "\n";
  }
  return text;
}

std::string log_of(const JobRecord& rec) {
  std::string log;
  for (const LogLine& line : rec.log) {
    log += (line.error ? "E " : "O ") + line.text + "\n";
  }
  return log;
}

}  // namespace

namespace {

// Replaces the engines so the next job's worker starts in the current live
// mode; deferred (live_reset_pending) while a job loads, runs or is paused.
void apply_live_mode(Session& session) {
  session.live_reset_pending = session.engine == EngineStatus::available && !session.jobs.reset_engines().ok();
}

}  // namespace

void subscribe_live_data(Session& session) {
  if (session.live_subscribers->fetch_add(1) == 0) {
    apply_live_mode(session);
  }
}

void unsubscribe_live_data(Session& session) {
  std::uint32_t held = session.live_subscribers->load();
  while (held > 0 && !session.live_subscribers->compare_exchange_weak(held, held - 1)) {
  }
  if (held == 1) {
    apply_live_mode(session);
  }
}

bool live_data_wanted(const Session& session) {
  return session.live_subscribers->load() > 0;
}

JobManager& job_manager(cmd::CommandContext& ctx, Session& session) {
  if (session.live_reset_pending) {
    apply_live_mode(session);
  }
  if (session.engine != EngineStatus::unknown) {
    return session.jobs;
  }
  platform::WorkerHost& host = ctx.services().workers;
  JobManagerOptions options;
  options.pool = host_pool();
  if (host.supported()) {
    std::vector<std::string> roots;
    for (const auto& root : ctx.services().pdks.roots()) {
      roots.push_back(root.string());
    }
    options.make_engine = [&host, roots, live = session.live_subscribers]() {
      WorkerEngineOptions worker;
      worker.readonly_roots = roots;
      worker.live_data = live->load() > 0;  // M9 R10: no per-point callback without a viewer
      return make_worker_engine(&host, worker);
    };
    session.engine = EngineStatus::available;
  } else {
    session.engine = EngineStatus::unavailable;
    session.engine_reason = "this platform cannot start the simulation worker";
  }
  session.jobs = JobManager(std::move(options));
  return session.jobs;
}

ResultStore& result_store(cmd::CommandContext& ctx, Session& session) {
  if (session.results.files == nullptr) {
    session.results.files = &ctx.services().files;
  }
  if (session.results.root.empty()) {
    session.results.root = "sim";
  }
  return session.results;
}

namespace {

bool is_final(JobState s) {
  return s == JobState::completed || s == JobState::failed || s == JobState::cancelled;
}

/// The files of a final job. False when a write failed; `raw` is the
/// `result.raw` written (empty without vectors or on a failed write).
/// `streamed` is the `result.raw` the job wrote while it ran, if any
/// (Q-SIM-40).
bool write_job_files(ResultStore& store, const JobRecord& rec, const PreparedDeck& deck, platform::Path& raw,
                     RawStream* streamed) {
  const JobId& id = rec.job.id;
  const platform::Path folder = store.root / id;
  (void)store.files->create_directories(folder);
  bool ok = store.files->write_atomic(folder / "log.txt", log_of(rec)).ok();
  ok = store.files->write_atomic(folder / "deck.spice", text_of(deck.lines)).ok() && ok;
  const std::vector<Vector>& vectors = result_vectors(rec);
  const bool has_vectors = !vectors.empty() || !rec.earlier_plots.empty();
  // M9 R13: a run of several plots stores them all; a run of one plot as
  // before, completing the file it streamed while it ran (Q-SIM-40).
  const bool raw_ok =
      has_vectors && (rec.earlier_plots.empty()
                          ? store.write_raw(id, cmdimpl::plot_name(vectors), vectors, streamed).ok()
                          : store.write_raw(id, cmdimpl::result_plot_list(rec)).ok());
  ok = (!has_vectors || raw_ok) && ok;
  ok = store.files->write_atomic(folder / "job.json", render_job_json(metadata(rec, deck))).ok() && ok;
  raw = raw_ok ? folder / "result.raw" : platform::Path{};
  return ok;
}

/// The job's RawStream taken out of Session::raw_streams (nullptr: none).
std::shared_ptr<RawStream> take_stream(Session& session, const JobId& id) {
  auto node = session.raw_streams.extract(id);
  return node.empty() ? nullptr : std::move(node.mapped());
}

/// The kept jobs that reached a final state, each taken out of
/// Session::unstored with its deck.
std::vector<std::pair<JobId, PreparedDeck>> take_finished(Session& session) {
  std::vector<std::pair<JobId, PreparedDeck>> out;
  for (auto it = session.unstored.begin(); it != session.unstored.end();) {
    const auto state = session.jobs.state(it->first);
    if (state && !is_final(*state)) {
      ++it;
      continue;
    }
    out.emplace_back(it->first, std::move(it->second));
    it = session.unstored.erase(it);
  }
  return out;
}

}  // namespace

platform::Path store_job(cmd::CommandContext& ctx, Session& session, const JobId& id, const PreparedDeck& deck) {
  const JobRecord* rec = session.jobs.record(id);
  if (rec == nullptr) {
    return {};
  }
  ResultStore& store = result_store(ctx, session);
  platform::Path raw;
  const std::shared_ptr<RawStream> streamed = take_stream(session, id);
  if (!write_job_files(store, *rec, deck, raw, streamed.get())) {
    ctx.emit(diag::make(cmd_codes::kStoreWarning, "sim: the results of job " + id + " could not be stored in " +
                                                      (store.root / id).generic_string()));
  }
  session.unstored.erase(id);  // stored once
  return raw;
}

void keep_for_store(cmd::CommandContext& ctx, Session& session, const JobId& id, PreparedDeck deck) {
  const ResultStore& store = result_store(ctx, session);
  session.unstored.insert_or_assign(id, std::move(deck));
  // Q-SIM-40: its `result.raw` is written while it runs.
  if (std::shared_ptr<RawStream> stream = store.open_raw_stream(id, &cmdimpl::plot_name)) {
    session.jobs.stream_points(id, [stream](std::span<const Vector> vectors, std::size_t points, double fraction) {
      stream->points(vectors, points, fraction);
    });
    session.raw_streams.insert_or_assign(id, std::move(stream));
  }
}

void store_finished_jobs(cmd::CommandContext& ctx, Session& session) {
  for (const auto& [id, deck] : take_finished(session)) {
    (void)store_job(ctx, session, id, deck);
  }
}

void store_finished_jobs(Session& session) {
  if (session.results.files == nullptr) {
    return;  // keep_for_store sets the store up; nothing was kept
  }
  for (const auto& [id, deck] : take_finished(session)) {
    const std::shared_ptr<RawStream> streamed = take_stream(session, id);
    if (const JobRecord* rec = session.jobs.record(id)) {
      platform::Path raw;
      (void)write_job_files(session.results, *rec, deck, raw, streamed.get());
    }
  }
}

namespace cmdimpl {

bool store_point_files(platform::FileSystem& files, const platform::Path& folder, const JobRecord& rec,
                       const PreparedDeck& deck, const std::vector<Vector>* raw_vectors) {
  (void)files.create_directories(folder);
  bool ok = files.write_atomic(folder / "log.txt", log_of(rec)).ok();
  ok = files.write_atomic(folder / "deck.spice", text_of(deck.lines)).ok() && ok;
  if (raw_vectors != nullptr && !raw_vectors->empty()) {
    RawWriteOptions options;
    options.title = rec.job.id;
    const std::string name = plot_name(*raw_vectors);
    const bool valid = check_raw_plot(name, *raw_vectors).ok();
    const auto produce = [&](const platform::ChunkSink& sink) {
      return stream_raw(name, *raw_vectors, options, sink).ok();
    };
    ok = valid && files.write_atomic_stream(folder / "result.raw", produce).ok() && ok;
  }
  return files.write_atomic(folder / "job.json", render_job_json(metadata(rec, deck))).ok() && ok;
}

}  // namespace cmdimpl

}  // namespace hefesto::sim
