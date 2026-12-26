// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hefesto-simd with the real hefesto-ngspice-adapter plugin (built with
// HEFESTO_BUILD_NGSPICE=ON), found next to the worker like an installed one
// (openspec/changes/m9-lvs-simulation design D2, D9; capability
// simulation-engine-embedding). Owner: SIMD.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <memory>
#include <cmath>
#include <filesystem>
#include <iterator>
#include <fstream>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/sim/engine/job_manager.hpp"
#include "worker_fixture.hpp"

using hefesto::test::Recorder;
using hefesto::test::TempDir;
using hefesto::test::WorkerOptions;
namespace sim = hefesto::sim;
using namespace std::chrono_literals;

namespace {

WorkerOptions real(const TempDir& job) {
  WorkerOptions options;  // no --adapter: the plugin next to hefesto-simd
  options.job_dir = job.path().string();
  return options;
}

std::unique_ptr<sim::Engine> start(hefesto::cli::PosixWorkerHost& host, const WorkerOptions& options,
                                   Recorder& recorder) {
  auto engine = hefesto::test::start_worker(host, options);
  REQUIRE(engine.ok());
  engine.value()->set_callbacks(recorder.callbacks());
  return std::move(engine).value();
}

const sim::Vector* find(const std::vector<sim::Vector>& vectors, const std::string& name) {
  const auto it = std::find_if(vectors.begin(), vectors.end(), [&](const sim::Vector& v) { return v.name == name; });
  return it == vectors.end() ? nullptr : &*it;
}

std::vector<std::string> rc_deck(int ohms) {
  return {"* rc low-pass",
          "V1 in 0 PULSE(0 1 0 1n 1n 1u 2u)",
          "R1 in out " + std::to_string(ohms),
          "C1 out 0 1n",
          ".tran 10n 2u",
          ".end"};
}

// trnoise and an agauss parameter: the random draws of "Reproducible random sources".
std::vector<std::string> noise_deck(int index) {
  return {"* noise " + std::to_string(index),
          ".param p = 'agauss(1, 0.1, 1)'",
          "Vn n 0 dc 0 trnoise(1m 1n 0 0)",
          "Rn n 0 1k",
          "Vp pv 0 dc {p}",
          "Rp pv 0 " + std::to_string(1 + index) + "k",
          ".tran 1n 100n",
          ".end"};
}

}  // namespace

TEST_CASE("Engine adapter boundary: an RC transient runs in the worker and its vectors are copied out",
          "[cap:simulation-engine-embedding][req:Engine adapter boundary]") {
  const TempDir job{"ng-rc"};
  hefesto::cli::PosixWorkerHost host;
  Recorder recorder;
  const auto engine = start(host, real(job), recorder);
  const std::vector<sim::Vector> vectors = hefesto::test::run_job(*engine, recorder, rc_deck(1000));
  const sim::Vector* time = find(vectors, "time");
  const sim::Vector* out = find(vectors, "out");
  REQUIRE(time != nullptr);
  REQUIRE(out != nullptr);
  CHECK(time->type == "time");
  CHECK(out->type == "voltage");
  REQUIRE(out->real.size() == time->real.size());
  REQUIRE(out->real.size() > 10);
  CHECK(time->real.back() == 2e-6);
  // tau = 1 us: at 1 us the output has charged to about 1 - 1/e.
  const auto at_1us = std::lower_bound(time->real.begin(), time->real.end(), 1e-6) - time->real.begin();
  CHECK(std::abs(out->real[static_cast<std::size_t>(at_1us)] - 0.632) < 0.02);
}

// PR #190 regression: ngSpice_AllVecs lists a plot's vectors newest first, so
// the adapter sent the scale last and a `tran` was stored as plot "dc1" with
// the source's branch current as its scale. The scale now comes first, in
// the order of ngspice's own raw files, for every analysis type.
TEST_CASE("Final vector retrieval: the real adapter sends the scale vector first",
          "[cap:simulation-analyses-and-results][req:Final vector retrieval]") {
  const TempDir job{"ng-scale"};
  hefesto::cli::PosixWorkerHost host;
  Recorder recorder;
  const auto engine = start(host, real(job), recorder);
  const std::vector<std::pair<std::string, std::string>> analyses{
      {".tran 10n 1u", "time"}, {".dc vin 0 1 0.5", "v-sweep"}, {".ac dec 2 1 1meg", "frequency"}};
  for (const auto& [card, scale] : analyses) {
    INFO(card);
    const std::vector<sim::Vector> vectors = hefesto::test::run_job(
        *engine, recorder, {"* scale", "Vin in 0 dc 0 ac 1", "R1 in out 1k", "C1 out 0 1n", card, ".end"});
    REQUIRE(vectors.size() == 4);
    CHECK(vectors.front().name == scale);
    CHECK(vectors[1].name == "in");
    CHECK(vectors[2].name == "out");
    CHECK(vectors.back().name == "vin#branch");
  }
}

// M9 R13 regression (SIM-RES-01, SIM-RUN-03): the adapter sent the current
// plot only, so an `op` then `tran` run kept `tran` alone. Every plot the
// run created comes now, oldest first and each with its plot name; a second
// job in the same worker gets only its own plots.
TEST_CASE("Final vector retrieval: the real adapter sends every plot of the run",
          "[cap:simulation-analyses-and-results][req:Final vector retrieval]") {
  const TempDir job{"ng-plots"};
  hefesto::cli::PosixWorkerHost host;
  Recorder recorder;
  const auto engine = start(host, real(job), recorder);
  const std::vector<std::string> deck{"* plots", "V1 in 0 1", "R1 in out 1k", "C1 out 0 1n",
                                      ".control",  "op",        "tran 10n 100n", ".endc", ".end"};
  for (int run = 0; run < 2; ++run) {
    INFO(run);
    const std::vector<sim::Vector> vectors = hefesto::test::run_job(*engine, recorder, deck);
    REQUIRE(vectors.size() == 7);  // op: in, out, v1#branch; tran: time, in, out, v1#branch
    CHECK(vectors.front().plot.starts_with("op"));
    CHECK(vectors.front().name == "in");
    CHECK(vectors[3].name == "time");
    CHECK(vectors[3].plot.starts_with("tran"));
    CHECK(std::all_of(vectors.begin() + 3, vectors.end(), [&](const sim::Vector& v) { return v.plot == vectors[3].plot; }));
  }
}

namespace {

// Makes `folder` the working folder for its lifetime.
struct WorkingFolder {
  explicit WorkingFolder(const std::filesystem::path& folder) { std::filesystem::current_path(folder); }
  WorkingFolder(const WorkingFolder&) = delete;
  WorkingFolder& operator=(const WorkingFolder&) = delete;
  ~WorkingFolder() { std::filesystem::current_path(previous); }
  std::filesystem::path previous = std::filesystem::current_path();
};

// A `sim` console over the local file system with the real worker pool.
struct RealConsole {
  hefesto::platform::PortableServices services;
  hefesto::settings::ProjectSettings project;
  hefesto::cmd::ScriptSession script{project};
  hefesto::cmd::CommandRegistry registry;
  hefesto::editor::EditorState editor;
  hefesto::cli::PosixWorkerHost host;
  std::unique_ptr<hefesto::cmd::Dispatcher> dispatcher;

  RealConsole(const TempDir& folder, bool magic_compat)
      : services(hefesto::platform::PortableOptions{folder.path(), {}, false, true}) {
    project.compat.magic_compat = magic_compat;
    REQUIRE(hefesto::cmd::register_all_commands(registry));
    dispatcher = std::make_unique<hefesto::cmd::Dispatcher>(registry, services.view(), project, script);
    dispatcher->set_editor(&editor);
    sim::JobManagerOptions options;
    options.make_engine = [this]() {
      sim::WorkerEngineOptions worker;
      worker.program = HEFESTO_SIMD;
      worker.live_data = false;
      return sim::make_worker_engine(&host, worker);
    };
    options.pool = sim::PoolInputs{16, 0, 0, 1};
    editor.sim.jobs = sim::JobManager(std::move(options));
    editor.sim.engine = sim::EngineStatus::available;
  }

  std::string ok(std::vector<std::string> args) {
    hefesto::cmd::Invocation invocation;
    invocation.name = "sim";
    invocation.args = std::move(args);
    invocation.origin = hefesto::cmd::Origin::script;
    const auto result = dispatcher->execute(invocation);
    INFO((result.diagnostics.empty() ? std::string{} : result.diagnostics.front().text));
    REQUIRE(result.ok());
    return result.value.to_string();
  }
};

}  // namespace

TEST_CASE("Final vector retrieval: a transient job is stored as tran1 with time first, in both compat modes",
          "[cap:simulation-analyses-and-results][req:Final vector retrieval]") {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    const TempDir folder{compat ? "ng-store-compat" : "ng-store-native"};
    {
      std::ofstream deck{folder.path() / "rc.cir"};
      deck << "* rc\nVin in 0 PULSE(0 1 0 1n 1n 1u 2u)\nR1 in out 1k\nC1 out 0 1n\n.tran 10n 2u\n.end\n";
    }
    const WorkingFolder inside{folder.path()};  // the deck and the result store are relative to it
    RealConsole console{folder, compat};
    console.ok({"testbench", "new", "rc"});
    console.ok({"dut", "none", "rc.cir"});
    const std::string id = console.ok({"run", "-wait"});
    CHECK(console.ok({"plots", id}) == "tran1");
    CHECK(console.ok({"vectors", id, "tran1"}) == "time v(in) v(out) i(vin)");
    std::ifstream raw{folder.path() / "sim" / id / "result.raw", std::ios::binary};
    REQUIRE(raw.good());
    const std::string text{std::istreambuf_iterator<char>{raw}, std::istreambuf_iterator<char>{}};
    CHECK(text.find("Plotname: tran1\n") != std::string::npos);
    CHECK(text.find("Variables:\n\t0\ttime\ttime\n\t1\tv(in)\tvoltage\n") != std::string::npos);
    std::ifstream json{folder.path() / "sim" / id / "job.json"};
    const std::string metadata{std::istreambuf_iterator<char>{json}, std::istreambuf_iterator<char>{}};
    CHECK(metadata.find("\"scale\": \"time\"") != std::string::npos);
  }
}

// Q-SIM-33: a transient long enough for several progress reports, whose
// vectors are sent while it runs: two fresh workers give the same vectors bit
// for bit (a lost or repeated chunk would change them), every vector as long
// as the scale, and a pause in the middle gives a consistent partial result.
std::vector<std::string> long_rc_deck() {
  return {"* long rc", "V1 in 0 PULSE(0 1 0 1n 1n 1u 2u)", "R1 in out 1k", "C1 out 0 1n", ".tran 0.5n 400u", ".end"};
}

TEST_CASE("Result vectors while a transient runs: they arrive whole and equal in two fresh workers",
          "[cap:simulation-engine-embedding][req:Reading vectors during a run]") {
  const auto run = [](std::size_t& reports) {
    const TempDir job{"ng-streamed"};
    hefesto::cli::PosixWorkerHost host;
    Recorder recorder;
    const auto engine = start(host, real(job), recorder);
    auto counter = std::make_shared<std::atomic<std::size_t>>(0);
    sim::EngineCallbacks callbacks = recorder.callbacks();
    callbacks.on_progress = [counter](std::string_view status, double) {
      if (status == "tran") {
        counter->fetch_add(1);
      }
    };
    engine->set_callbacks(callbacks);
    std::vector<sim::Vector> vectors = hefesto::test::run_job(*engine, recorder, long_rc_deck());
    reports = counter->load();
    return vectors;
  };
  std::size_t reports = 0;
  std::size_t ignored = 0;
  const std::vector<sim::Vector> first = run(reports);
  const std::vector<sim::Vector> second = run(ignored);
  CHECK(reports > 0);  // the run was long enough to send vectors while it ran
  REQUIRE(first.size() == 4);
  CHECK(first.front().name == "time");
  CHECK(std::abs(first.front().real.back() - 400e-6) < 1e-15);
  for (const sim::Vector& v : first) {
    CHECK(v.real.size() == first.front().real.size());
  }
  CHECK(std::adjacent_find(first.front().real.begin(), first.front().real.end(),
                           [](double a, double b) { return b <= a; }) == first.front().real.end());
  REQUIRE(second.size() == first.size());
  for (std::size_t i = 0; i < first.size(); ++i) {
    CHECK(second[i].name == first[i].name);
    CHECK(second[i].real == first[i].real);
  }
}

TEST_CASE("Result vectors while a transient runs: a paused run's partial vectors are consistent",
          "[cap:simulation-engine-embedding][req:Reading vectors during a run]") {
  const TempDir job{"ng-streamed-pause"};
  hefesto::cli::PosixWorkerHost host;
  Recorder recorder;
  const auto engine = start(host, real(job), recorder);
  REQUIRE(engine->load(long_rc_deck()).ok());
  REQUIRE(engine->run().ok());
  std::this_thread::sleep_for(300ms);  // past the first progress report
  REQUIRE(engine->pause().ok());
  REQUIRE(recorder.wait_for(sim::EngineState::paused));
  const auto partial = engine->vectors();
  REQUIRE(partial.ok());
  REQUIRE(partial.value().size() == 4);
  for (const sim::Vector& v : partial.value()) {
    CHECK(v.real.size() == partial.value().front().real.size());
  }
  recorder.reset();
  REQUIRE(engine->resume().ok());
  REQUIRE(recorder.wait_for(sim::EngineState::loaded));
  const auto whole = engine->vectors();
  REQUIRE(whole.ok());
  REQUIRE(whole.value().size() == 4);
  CHECK(std::abs(whole.value().front().real.back() - 400e-6) < 1e-15);
  CHECK(whole.value().front().real.size() > partial.value().front().real.size());
  for (const sim::Vector& v : whole.value()) {
    CHECK(v.real.size() == whole.value().front().real.size());
  }
}

// M9 R10 (sim-bench overhead): the adapter no longer gathers points closer
// than 2 ms; the live stream still delivers time-first points of the run.
TEST_CASE("Live stream: a transient in the real adapter streams scale-first points",
          "[cap:simulation-engine-embedding][req:Callback contract]") {
  const TempDir job{"ng-stream"};
  hefesto::cli::PosixWorkerHost host;
  Recorder recorder;
  const auto engine = start(host, real(job), recorder);
  std::mutex mutex;
  std::vector<std::pair<std::string, double>> points;
  sim::EngineCallbacks callbacks = recorder.callbacks();
  callbacks.on_data = [&](std::string_view name, double value) {
    const std::lock_guard lock{mutex};
    points.emplace_back(std::string{name}, value);
  };
  engine->set_callbacks(callbacks);
  // 200 000 points: a run of tens of milliseconds, several stream intervals.
  hefesto::test::run_job(*engine, recorder,
                         {"* rc", "V1 in 0 PULSE(0 1 0 1n 1n 1u 2u)", "R1 in out 1k", "C1 out 0 1n",
                          ".tran 0.1n 20u", ".end"});
  const std::lock_guard lock{mutex};
  REQUIRE_FALSE(points.empty());
  CHECK(points.front().first == "time");
  double last = -1.0;
  for (const auto& [name, value] : points) {
    if (name == "time") {
      CHECK(value >= last);
      CHECK(value <= 20e-6);
      last = value;
    }
  }
}

// M9 R10 (sim-bench): hefesto-simd --no-live-data registers no data callback
// with ngspice: no point is streamed, `.meas` still prints, and the final
// vectors are those of a worker that streams.
TEST_CASE("Live stream: without live data no point is streamed and the vectors are unchanged",
          "[cap:simulation-engine-embedding][req:Callback contract]") {
  const auto run = [](bool live, std::size_t& streamed, bool& measured) {
    const TempDir job{live ? "ng-live" : "ng-quiet"};
    hefesto::cli::PosixWorkerHost host;
    Recorder recorder;
    sim::WorkerEngineOptions options;
    options.program = HEFESTO_SIMD;
    options.job_dir = job.path().string();
    options.live_data = live;
    auto made = sim::worker::make(&host, options, {});
    REQUIRE(made.ok());
    std::unique_ptr<sim::Engine> engine = std::move(made).value();
    auto counter = std::make_shared<std::atomic<std::size_t>>(0);
    sim::EngineCallbacks callbacks = recorder.callbacks();
    callbacks.on_data = [counter](std::string_view, double) { counter->fetch_add(1); };
    engine->set_callbacks(callbacks);
    std::vector<sim::Vector> vectors =
        hefesto::test::run_job(*engine, recorder,
                               {"* rc", "V1 in 0 PULSE(0 1 0 1n 1n 1u 2u)", "R1 in out 1k", "C1 out 0 1n",
                                ".tran 0.1n 20u", ".meas tran vmax MAX v(out)", ".end"});
    streamed = counter->load();
    const std::vector<std::string> output = recorder.output();
    measured = std::any_of(output.begin(), output.end(),
                           [](const std::string& line) { return line.find("vmax") != std::string::npos; });
    return vectors;
  };
  std::size_t streamed_live = 0;
  std::size_t streamed_quiet = 0;
  bool measured_live = false;
  bool measured_quiet = false;
  const std::vector<sim::Vector> live = run(true, streamed_live, measured_live);
  const std::vector<sim::Vector> quiet = run(false, streamed_quiet, measured_quiet);
  CHECK(streamed_live > 0);
  CHECK(streamed_quiet == 0);
  CHECK(measured_live);
  CHECK(measured_quiet);
  REQUIRE(quiet.size() == live.size());
  for (std::size_t i = 0; i < live.size(); ++i) {
    CHECK(quiet[i].name == live[i].name);
    CHECK(quiet[i].real == live[i].real);
  }
}

TEST_CASE("Thread state: running, then out of running",
          "[cap:simulation-engine-embedding][req:Callback contract]") {
  const TempDir job{"ng-state"};
  hefesto::cli::PosixWorkerHost host;
  Recorder recorder;
  const auto engine = start(host, real(job), recorder);
  hefesto::test::run_job(*engine, recorder, rc_deck(1000));
  const auto states = recorder.states();
  const auto running = std::find(states.begin(), states.end(), sim::EngineState::running);
  REQUIRE(running != states.end());
  CHECK(std::find(running, states.end(), sim::EngineState::loaded) != states.end());
}

TEST_CASE("Error stream classification: the stderr prefix is removed",
          "[cap:simulation-engine-embedding][req:Callback contract]") {
  const TempDir job{"ng-stderr"};
  hefesto::cli::PosixWorkerHost host;
  Recorder recorder;
  const auto engine = start(host, real(job), recorder);
  (void)engine->load({"* missing subckt", "X1 a b xinv", ".end"});
  const auto lines = recorder.output();
  CHECK(std::any_of(lines.begin(), lines.end(),
                    [](const std::string& l) { return l.find("unknown subckt") != std::string::npos; }));
  CHECK(std::none_of(lines.begin(), lines.end(), [](const std::string& l) { return l.starts_with("stderr "); }));
}

TEST_CASE("Stray .spiceinit ignored: the worker reads no .spiceinit from its directory",
          "[cap:simulation-engine-embedding][req:Deterministic engine initialisation]") {
  const TempDir job{"ng-spiceinit"};
  std::ofstream{job.path() / ".spiceinit"} << "echo spiceinit-was-read\nset ngbehavior=ps\n";
  hefesto::cli::PosixWorkerHost host;
  Recorder recorder;
  const auto engine = start(host, real(job), recorder);
  hefesto::test::run_job(*engine, recorder, rc_deck(1000));
  CHECK_FALSE(recorder.said("spiceinit-was-read"));
}

// Q-SIM-38 regression (sim-bench inverter overhead): `set norefvalue` is part
// of the fixed initialisation. Without it ngspice reads the process CPU clock
// at every stored point and, once 0.25 s of CPU time has passed, prints its
// timed "Reference value" progress text into the job log. A transient that
// runs well past 0.25 s prints none.
TEST_CASE("Deterministic engine initialisation: no timed reference-value text in a long transient",
          "[cap:simulation-engine-embedding][req:Deterministic engine initialisation]") {
  const TempDir job{"ng-norefvalue"};
  hefesto::cli::PosixWorkerHost host;
  Recorder recorder;
  const auto engine = start(host, real(job), recorder);
  const auto started = std::chrono::steady_clock::now();
  const std::vector<sim::Vector> vectors = hefesto::test::run_job(*engine, recorder, long_rc_deck());
  REQUIRE_FALSE(vectors.empty());
  CHECK(std::chrono::steady_clock::now() - started > 500ms);  // long enough for the text to be due
  const std::vector<std::string> output = recorder.output();
  CHECK(std::none_of(output.begin(), output.end(),
                     [](const std::string& line) { return line.find("Reference value") != std::string::npos; }));
}

TEST_CASE("Reproducible random sources: two fresh workers give bit-identical vectors",
          "[cap:simulation-engine-embedding][req:Deterministic engine initialisation]") {
  const TempDir job{"ng-seed"};
  hefesto::cli::PosixWorkerHost host;
  std::vector<std::vector<sim::Vector>> runs;
  for (int i = 0; i < 2; ++i) {
    Recorder recorder;
    const auto engine = start(host, real(job), recorder);
    runs.push_back(hefesto::test::run_job(*engine, recorder, noise_deck(0)));
  }
  REQUIRE(runs[0].size() == runs[1].size());
  for (std::size_t v = 0; v < runs[0].size(); ++v) {
    CHECK(runs[0][v].name == runs[1][v].name);
    CHECK(runs[0][v].real == runs[1][v].real);
  }
  const sim::Vector* noise = find(runs[0], "n");
  REQUIRE(noise != nullptr);
  CHECK(std::any_of(noise->real.begin(), noise->real.end(), [](double x) { return x != 0.0; }));
}

TEST_CASE("50 ngspice jobs in one worker equal the same jobs each in a fresh worker",
          "[cap:simulation-engine-embedding][req:Single engine instance per address space]") {
  const TempDir job{"ng-reuse"};
  hefesto::cli::PosixWorkerHost host;
  constexpr int kJobs = 50;
  std::vector<std::vector<sim::Vector>> reused;
  {
    Recorder recorder;
    const auto engine = start(host, real(job), recorder);
    for (int i = 0; i < kJobs; ++i) {
      reused.push_back(hefesto::test::run_job(*engine, recorder, noise_deck(i)));
    }
  }
  for (int i = 0; i < kJobs; ++i) {
    Recorder recorder;
    const auto engine = start(host, real(job), recorder);
    const auto fresh = hefesto::test::run_job(*engine, recorder, noise_deck(i));
    const auto& before = reused[static_cast<std::size_t>(i)];
    REQUIRE(fresh.size() == before.size());
    for (std::size_t v = 0; v < fresh.size(); ++v) {
      CHECK(fresh[v].name == before[v].name);
      CHECK(fresh[v].real == before[v].real);  // bit for bit
    }
  }
}
