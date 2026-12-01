// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `schematic simulate` (hefesto/schem/sim/simulate.hpp).
//
// Added in M9 R5 (SCHEMSIM, task 16.1). Owner: SCHEMSIM.

#include "hefesto/schem/sim/simulate.hpp"

#include <algorithm>
#include <chrono>
#include <thread>
#include <utility>
#include <vector>

#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/sim/engine/engine.hpp"
#include "hefesto/sim/engine/pool.hpp"
#include "hefesto/sim/result/result_store.hpp"
#include "schem/sim/text.hpp"
#include "sim/deck/schematic_source.hpp"

namespace hefesto::schem {

namespace {

constexpr std::string_view kJobFailedCode = "SCHEM-SIM-005";
const platform::Path kResultRoot{"sim"};  // the `sim` command's result store root

bool is_final(sim::JobState state) {
  return state == sim::JobState::completed || state == sim::JobState::failed || state == sim::JobState::cancelled;
}

std::string_view state_name(sim::JobState state) {
  switch (state) {
    case sim::JobState::queued: return "queued";
    case sim::JobState::preparing: return "preparing";
    case sim::JobState::loading: return "loading";
    case sim::JobState::running: return "running";
    case sim::JobState::paused: return "paused";
    case sim::JobState::completed: return "completed";
    case sim::JobState::failed: return "failed";
    case sim::JobState::cancelled: return "cancelled";
  }
  return "unknown";
}

std::vector<std::string> pdk_roots(cmd::CommandContext& ctx) {
  std::vector<std::string> roots;
  for (const auto& root : ctx.services().pdks.roots()) roots.push_back(root.string());
  return roots;
}

// True when `path` lies under the folder `root`.
bool under(const platform::Path& path, const std::string& root) {
  const platform::Path relative = path.lexically_normal().lexically_relative(platform::Path{root}.lexically_normal());
  return !relative.empty() && *relative.begin() != "..";
}

// The absolute files of the deck's `.lib <file> <section>` lines.
std::vector<platform::Path> library_files(const Deck& deck) {
  std::vector<platform::Path> files;
  for (const std::string_view line : sim_text::lines(deck.text)) {
    const std::vector<std::string_view> words = sim_text::words(line);
    if (words.size() < 3 || sim_text::lower(words[0]) != ".lib") continue;
    std::string_view file = words[1];
    if (file.size() >= 2 && (file.front() == '"' || file.front() == '\'')) file = file.substr(1, file.size() - 2);
    if (platform::Path{file}.is_absolute()) files.emplace_back(file);
  }
  return files;
}

// The PDK store root the deck's `.lib` files lie under (sim::prepare refuses
// a `.lib` file outside it, SIM-DECK-016); the first root otherwise.
std::string pdk_store(const std::vector<std::string>& roots, const Deck& deck) {
  const std::vector<platform::Path> files = library_files(deck);
  for (const std::string& root : roots) {
    if (std::all_of(files.begin(), files.end(), [&](const platform::Path& f) { return under(f, root); })) return root;
  }
  return roots.empty() ? std::string{} : roots.front();
}

// The plot name `sim run -wait` stores a job's vectors under.
std::string plot_name(const std::vector<sim::Vector>& vectors) {
  if (vectors.empty()) return {};
  const std::string scale = sim_text::lower(vectors.front().name);
  if (scale == "time") return "tran1";
  if (scale == "frequency") return "ac1";
  return vectors.front().real.size() <= 1 ? "op1" : "dc1";
}

// Stores the job's log, deck and vectors as `sim run -wait` does; a failed
// write is reported as a warning. Returns the result file written, or an
// empty path (no vectors, or the write failed).
platform::Path store_job(cmd::CommandContext& ctx, sim::Session& session, const sim::JobId& id,
                         const sim::PreparedDeck& deck) {
  const sim::JobRecord* record = session.jobs.record(id);
  if (record == nullptr) return {};
  sim::ResultStore& store = session.results;
  if (store.files == nullptr) store.files = &ctx.services().files;
  if (store.root.empty()) store.root = kResultRoot;
  const platform::Path folder = store.root / id;
  (void)store.files->create_directories(folder);
  std::string log;
  for (const sim::LogLine& line : record->log) log += (line.error ? "E " : "O ") + line.text + "\n";
  std::string text;
  for (const std::string& line : deck.lines) text += line + "\n";
  bool ok = store.files->write_atomic(folder / "log.txt", log).ok();
  ok = store.files->write_atomic(folder / "deck.spice", text).ok() && ok;
  bool raw = false;
  if (!record->vectors.empty()) raw = store.write_raw(id, sim::Plot{plot_name(record->vectors), record->vectors}).ok();
  if (!ok || (!record->vectors.empty() && !raw)) {
    ctx.emit(diag::make("SIM-CMD-015", "sim: the results of job " + id + " could not be stored in " +
                                           folder.generic_string()));
  }
  return raw ? stored_result_path(session, id) : platform::Path{};
}

diag::Diagnostic job_failure(const sim::JobRecord& record) {
  std::string text = "schematic simulate: job " + record.job.id + " " + std::string{state_name(record.job.state)};
  if (!record.diagnostics.empty()) text += ": " + record.diagnostics.front().text;
  return diag::make(kJobFailedCode, std::move(text));
}

void wait_for(sim::JobManager& jobs, const sim::JobId& id) {
  for (;;) {
    const auto state = jobs.state(id);
    if (!state || is_final(*state)) return;
    (void)jobs.poll_for(std::chrono::milliseconds(5));
  }
}

sim::Testbench testbench_of(const Document& document, const SimulateRequest& request) {
  sim::Testbench tb;
  tb.name = document.path.empty() ? std::string{"untitled"} : document.path.stem().generic_string();
  tb.dut = sim::CircuitSource{sim::CircuitSource::Kind::schematic, document.path.generic_string(),
                              sim::ParasiticMode::none};
  tb.pdk = request.pdk;
  tb.corner = request.corner.empty() ? std::string{"default"} : request.corner;
  return tb;
}

}  // namespace

sim::JobManager& session_jobs(cmd::CommandContext& ctx, sim::Session& session) {
  if (session.engine != sim::EngineStatus::unknown) return session.jobs;
  platform::WorkerHost& host = ctx.services().workers;
  sim::JobManagerOptions options;
  options.pool.physical_cores = std::max(1U, std::thread::hardware_concurrency());
  if (host.supported()) {
    options.make_engine = [&host, roots = pdk_roots(ctx)]() {
      sim::WorkerEngineOptions worker;
      worker.readonly_roots = roots;
      return sim::make_worker_engine(&host, worker);
    };
    session.engine = sim::EngineStatus::available;
  } else {
    session.engine = sim::EngineStatus::unavailable;
    session.engine_reason = "this platform cannot start the simulation worker";
  }
  session.jobs = sim::JobManager(std::move(options));
  return session.jobs;
}

platform::Path stored_result_path(const sim::Session& session, const sim::JobId& id) {
  const platform::Path& root = session.results.root.empty() ? kResultRoot : session.results.root;
  return root / id / "result.raw";
}

diag::Outcome<sim::JobId> simulate(cmd::CommandContext& ctx, const Document& testbench, const Deck& deck,
                                   const SimulateRequest& request) {
  editor::EditorState* editor = ctx.editor();
  if (editor == nullptr) return diag::make("SIM-DECK-013", "schematic simulate needs the editor");
  const sim::Testbench tb = testbench_of(testbench, request);
  sim::DeckContext context;
  context.files = &ctx.services().files;
  context.editor = editor;
  context.pdk_store = pdk_store(pdk_roots(ctx), deck);
  context.base_dir = testbench.path.parent_path().generic_string();
  auto prepared = sim::prepare_schematic_deck(tb, deck, context);
  if (!prepared.ok()) return prepared.error();
  // The warnings of preparation (the deck's own, Deck::diagnostics, are the
  // caller's: `schematic deck` emitted them when it built the deck).
  for (const diag::Diagnostic& d : prepared.value().diagnostics) ctx.emit(d);
  const sim::PreparedDeck kept = prepared.value();
  sim::Session& session = editor->sim;
  sim::JobManager& jobs = session_jobs(ctx, session);
  auto id = jobs.submit(std::move(prepared).value(), sim::JobOptions{tb.name, tb.corner, std::nullopt, 1});
  if (!id.ok()) return id.error();
  if (std::find(session.stored_jobs.begin(), session.stored_jobs.end(), id.value()) == session.stored_jobs.end()) {
    session.stored_jobs.push_back(id.value());
  }
  (void)jobs.poll();
  if (!request.wait) return id;
  wait_for(jobs, id.value());
  editor->schem.last_simulation_result = store_job(ctx, session, id.value(), kept);
  const sim::JobRecord* record = jobs.record(id.value());
  if (record != nullptr && record->job.state != sim::JobState::completed) return job_failure(*record);
  return id;
}

}  // namespace hefesto::schem
