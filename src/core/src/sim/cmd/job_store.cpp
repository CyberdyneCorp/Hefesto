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

#include "hefesto/cmd/context.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/sim/cmd/codes.hpp"
#include "hefesto/sim/cmd/commands.hpp"
#include "hefesto/sim/engine/pool.hpp"
#include "hefesto/sim/result/job_json.hpp"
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

/// The job's plot as job.json lists it: names and types, no data.
std::vector<Plot> plot_headers(const JobRecord& rec) {
  if (rec.vectors.empty()) {
    return {};
  }
  Plot plot{cmdimpl::plot_name(rec.vectors), {}};
  for (const Vector& v : rec.vectors) {
    plot.vectors.push_back(Vector{v.name, v.type, v.complex, {}, {}});
  }
  return {std::move(plot)};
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

JobManager& job_manager(cmd::CommandContext& ctx, Session& session) {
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
    options.make_engine = [&host, roots]() {
      WorkerEngineOptions worker;
      worker.readonly_roots = roots;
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

platform::Path store_job(cmd::CommandContext& ctx, Session& session, const JobId& id, const PreparedDeck& deck) {
  const JobRecord* rec = session.jobs.record(id);
  if (rec == nullptr) {
    return {};
  }
  ResultStore& store = result_store(ctx, session);
  const platform::Path folder = store.root / id;
  (void)store.files->create_directories(folder);
  bool ok = store.files->write_atomic(folder / "log.txt", log_of(*rec)).ok();
  ok = store.files->write_atomic(folder / "deck.spice", text_of(deck.lines)).ok() && ok;
  const bool has_vectors = !rec->vectors.empty();
  const bool raw = has_vectors && store.write_raw(id, Plot{cmdimpl::plot_name(rec->vectors), rec->vectors}).ok();
  ok = (!has_vectors || raw) && ok;
  ok = store.files->write_atomic(folder / "job.json", render_job_json(metadata(*rec, deck))).ok() && ok;
  if (!ok) {
    ctx.emit(diag::make(cmd_codes::kStoreWarning,
                        "sim: the results of job " + id + " could not be stored in " + folder.generic_string()));
  }
  return raw ? folder / "result.raw" : platform::Path{};
}

}  // namespace hefesto::sim
