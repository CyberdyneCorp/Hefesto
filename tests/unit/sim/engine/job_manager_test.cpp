// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// sim::JobManager with a fake Engine (task 5.5; design D9, D10, D-25 (a)):
// the queue and job states, the worker pool, engine reuse, and the fault
// policy (every fault replaces the engine). The fake runs the deck's first
// line as a script; the real worker faults (crash, controlled exit, missed
// heartbeat, oversize frame) reach the manager as on_state(failed), which is
// what the fake sends. Pause, resume and cancel behave like the adapter's
// (src/simd/adapter/ngspice_adapter.cpp): a halt reports `paused`, also for
// cancel; pause with nothing running is refused (SIM-ENGINE-010); cancel
// with nothing running succeeds and reports nothing.
//
// Owner: SIMENG.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "hefesto/sim/engine/job_manager.hpp"

namespace diag = hefesto::diag;
namespace sim = hefesto::sim;

namespace {

constexpr std::uint64_t kGiB = std::uint64_t{1} << 30;
constexpr std::uint64_t kMiB = std::uint64_t{1} << 20;

/// What the fake engines did, shared by every engine of one factory. Since
/// M9 R2 the factory, load and run run on the manager's loader threads, so
/// the counters are guarded; the tests read them after settle().
struct FakeHost {
  std::mutex mutex;
  std::uint64_t started = 0;
  std::uint64_t alive = 0;
  std::vector<std::uint64_t> loads;  // the engine number of each load, in order
  std::uint64_t cancels = 0;
  std::uint64_t runs = 0;
  std::uint64_t kills = 0;  // M9 R15: kill_worker calls
  class FakeEngine* last = nullptr;  // the engine started last
  sim::LoadOptions last_options;     // of the last load
  // `* slow-load` and `* slow-run` (and the factory when block_factory is
  // set before the first submit) wait until the gate opens.
  std::condition_variable gate_changed;
  bool gate_open = true;
  bool block_factory = false;

  void wait_gate() {
    std::unique_lock lock{mutex};
    gate_changed.wait(lock, [this] { return gate_open; });
  }
  void close_gate() {
    const std::lock_guard lock{mutex};
    gate_open = false;
  }
  void open_gate() {
    {
      const std::lock_guard lock{mutex};
      gate_open = true;
    }
    gate_changed.notify_all();
  }
};

class FakeEngine final : public sim::Engine {
 public:
  FakeEngine(FakeHost& host, std::uint64_t number) : host_(host), number_(number) {
    const std::lock_guard lock{host_.mutex};
    ++host_.alive;
    host_.last = this;
  }
  ~FakeEngine() override {
    const std::lock_guard lock{host_.mutex};
    --host_.alive;
    if (host_.last == this) {
      host_.last = nullptr;
    }
  }
  FakeEngine(const FakeEngine&) = delete;
  FakeEngine& operator=(const FakeEngine&) = delete;
  FakeEngine(FakeEngine&&) = delete;
  FakeEngine& operator=(FakeEngine&&) = delete;

  void set_callbacks(sim::EngineCallbacks callbacks) override { callbacks_ = std::move(callbacks); }

  diag::Status load(const std::vector<std::string>& deck, const sim::LoadOptions& options) override {
    {
      const std::lock_guard lock{host_.mutex};
      host_.loads.push_back(number_);
      host_.last_options = options;
    }
    script_ = deck.empty() ? std::string{} : deck.front();
    if (script_ == "* slow-load") {
      host_.wait_gate();  // a deck load of tens of seconds
    }
    if (script_ == "* load-reject") {
      callbacks_.on_error("Error: unknown subckt: xinv");
      return diag::make("SIM-ENGINE-009", "the deck was not loaded\nError: unknown subckt: xinv");
    }
    if (script_ == "* load-crash") {
      callbacks_.on_error("Error: last words");
      fault_ = diag::make("SIM-ENGINE-008", "simulation engine terminated: the worker was killed by signal 11\n"
                                            "Error: last words");
      callbacks_.on_state(sim::EngineState::failed);
      return *fault_;
    }
    callbacks_.on_state(sim::EngineState::loaded);
    return diag::Done{};
  }

  diag::Status run() override {
    {
      const std::lock_guard lock{host_.mutex};
      ++host_.runs;
    }
    callbacks_.on_state(sim::EngineState::running);
    running_ = script_ == "* hold" || script_ == "* slow-run" || script_ == "* progress" || script_ == "* stream";
    if (script_ == "* slow-run") {
      host_.wait_gate();  // the run started; the loader has not returned yet
    }
    if (script_ == "* ok" || script_ == "* slow-load") {
      callbacks_.on_output("Note: no compatibility mode selected");
      callbacks_.on_state(sim::EngineState::loaded);
    } else if (script_ == "* warning") {
      callbacks_.on_error("Warning: singular matrix fixed");
      callbacks_.on_state(sim::EngineState::loaded);
    } else if (script_ == "* timestep") {
      callbacks_.on_error("Error: Timestep too small");
      callbacks_.on_state(sim::EngineState::loaded);
    } else if (script_ == "* osdi-preload-missing") {
      // An engine built without sg13g2's modules answers the descriptor's
      // `osdi psp103.osdi` preload with these lines (M9 R11 integration).
      callbacks_.on_error("Error: OSDI model 'psp103' is not built into this app");
      callbacks_.on_error("Error: Library psp103.osdi couldn't be loaded!");
      callbacks_.on_state(sim::EngineState::loaded);
    } else if (script_ == "* meas-failed") {
      // ngspice's lines for a `.meas` it cannot evaluate, after a run that
      // succeeded (M9 R13, SIMADV-MEAS-04).
      callbacks_.on_error("Error: measure  e1 failed:");
      callbacks_.on_error("function 'err' currently not supported");
      callbacks_.on_error(".meas tran e1 err v(in) v(out) failed!");
      callbacks_.on_state(sim::EngineState::loaded);
    } else if (script_ == "* op-tran") {
      callbacks_.on_state(sim::EngineState::loaded);
    } else if (script_ == "* timestep-aborted") {
      // ngspice's own lines for a transient that stops on a too-small step:
      // no line starts with `Error` (M9 R11, SIM-RES-03).
      callbacks_.on_error("doAnalyses: TRAN:  Timestep too small; time = 1.2e-09: trouble with node out");
      callbacks_.on_error("run simulation(s) aborted");
      callbacks_.on_state(sim::EngineState::loaded);
    } else if (script_ == "* error-then-warnings") {
      callbacks_.on_error("Error: Timestep too small");
      for (int i = 0; i < 60; ++i) {
        callbacks_.on_error("Warning: timestep reduced " + std::to_string(i));
      }
      callbacks_.on_state(sim::EngineState::loaded);
    } else if (script_ == "* noplot") {
      callbacks_.on_output("Note: no analysis in the deck");
      callbacks_.on_state(sim::EngineState::loaded);
    } else if (script_ == "* killed") {
      callbacks_.on_error("Error: last words");
      fault_ = diag::make("SIM-ENGINE-008", "simulation engine terminated: the worker was killed by signal 11\n"
                                            "Error: last words");
      callbacks_.on_state(sim::EngineState::failed);
    } else if (script_ == "* segv") {
      // The worker died: WorkerEngine reports it as failed. A late line of
      // the dead engine must not reach the next job.
      callbacks_.on_state(sim::EngineState::failed);
      callbacks_.on_error("Error: late line of a dead engine");
    } else if (script_ == "* exit") {
      callbacks_.on_error("Error: unknown subckt: xinv");
      callbacks_.on_error("Error: ngspice.dll cannot recover");
      callbacks_.on_state(sim::EngineState::failed);
    } else if (script_ == "* flood" || script_ == "* flood-fail") {
      // A hostile worker: 200000 state frames in one run.
      for (int i = 0; i < 100000; ++i) {
        callbacks_.on_state(sim::EngineState::paused);
        callbacks_.on_state(sim::EngineState::running);
        if (i == 50000 && script_ == "* flood-fail") {
          callbacks_.on_state(sim::EngineState::failed);
        }
      }
      callbacks_.on_state(sim::EngineState::loaded);
    } else if (script_ == "* stream") {
      // M9 R3: 500 points of time and v(out) (1000 values, 8000 bytes), then
      // the analysis keeps running until it is cancelled.
      for (int i = 0; i < 500; ++i) {
        callbacks_.on_data("time", 1e-12 * i);
        callbacks_.on_data("v(out)", 0.5);
      }
    } else if (script_ == "* big") {
      callbacks_.on_state(sim::EngineState::loaded);  // 2000 real points: 16000 bytes
    } else if (script_ == "* log") {
      for (int i = 0; i < 10; ++i) {
        callbacks_.on_output(std::string(100, static_cast<char>('a' + i)));
      }
      callbacks_.on_state(sim::EngineState::loaded);
    } else if (script_ == "* progress") {
      callbacks_.on_progress("op", -1.0);
      callbacks_.on_progress("tran", 50.0);
    } else if (script_ == "* thread") {
      std::thread other([this] {
        callbacks_.on_output("from the engine thread");
        callbacks_.on_state(sim::EngineState::loaded);
      });
      other.join();
    }
    // "* hold": stays running until cancelled.
    return diag::Done{};
  }

  diag::Status pause() override {
    if (!running_) {
      return diag::make("SIM-ENGINE-010", "no analysis is running");
    }
    halt();
    return diag::Done{};
  }
  diag::Status resume() override {
    if (running_) {
      return diag::make("SIM-ENGINE-011", "engine busy");
    }
    running_ = true;
    callbacks_.on_state(sim::EngineState::running);
    return diag::Done{};
  }
  diag::Status cancel() override {
    ++host_.cancels;
    if (running_) {
      halt();
    }
    return diag::Done{};
  }

  // M9 R15 (R15-SIM-2): the worker dies as WorkerEngine reports a SIGKILL.
  diag::Status kill_worker() override {
    {
      const std::lock_guard lock{host_.mutex};
      ++host_.kills;
    }
    fault_ = diag::make("SIM-ENGINE-008", "simulation engine terminated: the worker was killed by signal 9");
    callbacks_.on_state(sim::EngineState::failed);
    return *fault_;
  }

  /// One output line of the running job, as its worker sends it.
  void send_line(std::string_view line) { callbacks_.on_output(line); }

  /// The worker crashed or was killed while idle: WorkerEngine reports
  /// `failed` through whatever callbacks it holds (M9 R10 warm starts).
  void die() { callbacks_.on_state(sim::EngineState::failed); }
  [[nodiscard]] std::uint64_t number() const noexcept { return number_; }

  /// The held analysis ends by itself (its `loaded` event is queued).
  void end_run() {
    running_ = false;
    callbacks_.on_state(sim::EngineState::loaded);
  }

  diag::Outcome<std::vector<sim::Vector>> vectors() const override {
    if (fault_) {
      return *fault_;
    }
    if (script_ == "* noplot") {
      return std::vector<sim::Vector>{};
    }
    if (script_ == "* big") {
      return std::vector<sim::Vector>{sim::Vector{"v(out)", "voltage", false, std::vector<double>(2000, 1.0), {}}};
    }
    if (script_ == "* op-tran") {  // two plots, as a reused engine numbers them (op3, tran7)
      return std::vector<sim::Vector>{
          sim::Vector{"v(out)", "voltage", false, {0.5}, {}, "op3"},
          sim::Vector{"time", "time", false, {0.0, 1e-9}, {}, "tran7"},
          sim::Vector{"v(out)", "voltage", false, {0.0, 0.9}, {}, "tran7"}};
    }
    return std::vector<sim::Vector>{sim::Vector{"v(out)", "voltage", false, {1.0, 2.0}, {}}};
  }

 private:
  FakeHost& host_;
  std::uint64_t number_;
  void halt() {
    running_ = false;
    callbacks_.on_state(sim::EngineState::paused);
  }

  sim::EngineCallbacks callbacks_;
  std::string script_;
  bool running_ = false;
  std::optional<diag::Diagnostic> fault_;
};

std::size_t count_text(const sim::JobRecord& rec, std::string_view text) {
  std::size_t n = 0;
  for (const diag::Diagnostic& d : rec.diagnostics) {
    if (d.text.find(text) != std::string::npos) {
      ++n;
    }
  }
  return n;
}

sim::JobManagerOptions options(FakeHost& host, sim::PoolInputs pool = {}) {
  sim::JobManagerOptions o;
  o.make_engine = [&host]() -> diag::Outcome<std::unique_ptr<sim::Engine>> {
    if (host.block_factory) {
      host.wait_gate();  // a worker handshake of up to 10 s
    }
    std::uint64_t number = 0;
    {
      const std::lock_guard lock{host.mutex};
      number = ++host.started;
    }
    return std::unique_ptr<sim::Engine>(std::make_unique<FakeEngine>(host, number));
  };
  o.pool = pool;
  o.now = [] { return std::chrono::system_clock::time_point{} + std::chrono::hours(24 * 365 * 50); };
  return o;
}

/// Polls until no job is loading and nothing is left to apply (M9 R2: the
/// loads run on loader threads). Bounded by time, not by poll count: a
/// flooding engine thread keeps every poll busy, and under ThreadSanitizer
/// its 200 000 frames take longer than a fixed number of polls.
void settle(sim::JobManager& jobs) {
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
  while (std::chrono::steady_clock::now() < deadline) {
    jobs.poll_for(std::chrono::milliseconds(5));
    if (jobs.loading() == 0 && jobs.poll() == 0) {
      return;
    }
  }
  FAIL("the job manager did not settle");
}

sim::PreparedDeck deck(std::string script) {
  sim::PreparedDeck d;
  d.lines = {std::move(script), ".tran 1n 10n", ".end"};
  return d;
}

sim::JobId submit(sim::JobManager& jobs, const std::string& script, const std::string& corner = "tt") {
  auto id = jobs.submit(deck(script), sim::JobOptions{"tb", corner, std::nullopt});
  REQUIRE(id.ok());
  return id.value();
}

bool has_code(const sim::JobRecord& rec, std::string_view code, std::string_view text) {
  for (const diag::Diagnostic& d : rec.diagnostics) {
    if (d.code == code && d.text == text) {
      return true;
    }
  }
  return false;
}

/// 8 physical cores and 32 GiB with the default result budget: N = 3.
const sim::PoolInputs kThreeWorkers{8, 32 * kGiB, 4 * kGiB + kMiB, std::nullopt};

}  // namespace

// Regression (M9 R10 sim-bench, PR #190): a completed job's vectors were
// copied into Job::vectors (~40 MB and ~10 000 fresh pages for rc1000).
// They are moved there; result_vectors() reads them, JobRecord::vectors
// keeps only a job's partial vectors.
TEST_CASE("A completed job's vectors are shared with Job::vectors, not copied",
          "[cap:simulation-analyses-and-results][req:Job lifecycle]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  const sim::JobId id = submit(jobs, "* ok");
  settle(jobs);
  const sim::JobRecord* rec = jobs.record(id);
  REQUIRE(rec != nullptr);
  REQUIRE(rec->job.state == sim::JobState::completed);
  REQUIRE(rec->job.vectors != nullptr);
  CHECK(rec->vectors.empty());
  CHECK(&sim::result_vectors(*rec) == rec->job.vectors.get());
  REQUIRE(sim::result_vectors(*rec).size() == 1);
  CHECK(sim::result_vectors(*rec)[0].name == "v(out)");
  sim::JobRecord partial;
  partial.vectors = {sim::Vector{"time", "time", false, {0.0}, {}}};
  CHECK(&sim::result_vectors(partial) == &partial.vectors);
}

TEST_CASE("A job goes queued, loading, running, completed and keeps its vectors",
          "[cap:simulation-analyses-and-results][req:Job lifecycle]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  const sim::JobId id = submit(jobs, "* ok");
  CHECK(jobs.state(id) == sim::JobState::queued);
  settle(jobs);
  const sim::JobRecord* rec = jobs.record(id);
  REQUIRE(rec != nullptr);
  CHECK(rec->job.state == sim::JobState::completed);
  REQUIRE(sim::result_vectors(*rec).size() == 1);
  CHECK(sim::result_vectors(*rec)[0].name == "v(out)");
  CHECK(rec->log == std::vector<sim::LogLine>{{false, "Note: no compatibility mode selected"}});
  CHECK(rec->diagnostics.empty());
}

TEST_CASE("Job ids carry the time, testbench and corner, with a suffix on collision",
          "[cap:simulation-analyses-and-results][req:Job lifecycle]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  const sim::JobId a = submit(jobs, "* ok");
  const sim::JobId b = submit(jobs, "* ok");
  const sim::JobId c = submit(jobs, "* ok");
  CHECK(a.size() == std::string{"YYYYMMDD-HHMMSS-tb-tt"}.size());
  CHECK(a.ends_with("-tb-tt"));
  CHECK(b == a + "-2");
  CHECK(c == a + "-3");
  auto point = jobs.submit(deck("* ok"), sim::JobOptions{"tb", "tt", sim::JobId{"rs1-p0"}});
  REQUIRE(point.ok());
  CHECK(point.value() == "rs1-p0");
  auto again = jobs.submit(deck("* ok"), sim::JobOptions{"tb", "tt", sim::JobId{"rs1-p0"}});
  REQUIRE_FALSE(again.ok());
  CHECK(again.error().code == "SIM-ENGINE-036");
}

TEST_CASE("Convergence failure: an Error line fails the job and keeps the partial result",
          "[cap:simulation-analyses-and-results][req:Job lifecycle]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  const sim::JobId id = submit(jobs, "* timestep");
  const sim::JobId next = submit(jobs, "* ok");
  settle(jobs);
  const sim::JobRecord* rec = jobs.record(id);
  CHECK(rec->job.state == sim::JobState::failed);
  CHECK(has_code(*rec, "SIM-ENGINE-032", "Error: Timestep too small"));
  CHECK(sim::result_vectors(*rec).size() == 1);
  // Not a fault: the engine is healthy and reused.
  CHECK(jobs.state(next) == sim::JobState::completed);
  CHECK(host.started == 1);
}

TEST_CASE("Convergence failure: ngspice's Timestep too small and aborted lines fail the job",
          "[cap:simulation-analyses-and-results][req:Job lifecycle]") {
  // Regression (M9 R11, SIM-RES-03): only lines starting with `Error` failed
  // a job, so this run, which has a plot, ended `completed`.
  FakeHost host;
  sim::JobManager jobs(options(host));
  const sim::JobId id = submit(jobs, "* timestep-aborted");
  settle(jobs);
  const sim::JobRecord* rec = jobs.record(id);
  CHECK(rec->job.state == sim::JobState::failed);
  CHECK(has_code(*rec, "SIM-ENGINE-032", "doAnalyses: TRAN:  Timestep too small; time = 1.2e-09: trouble with node out"));
  CHECK(has_code(*rec, "SIM-ENGINE-032", "run simulation(s) aborted"));
  CHECK(sim::result_vectors(*rec).size() == 1);
}

TEST_CASE("A failed .meas statement is logged and does not fail the job",
          "[cap:simulation-analyses-and-results][req:Job lifecycle]") {
  // Regression (M9 R13, row R13-SIM-1; SIMADV-MEAS-04): ngspice's
  // `Error: measure ... failed:` after a successful run failed the job.
  FakeHost host;
  sim::JobManager jobs(options(host));
  const sim::JobId id = submit(jobs, "* meas-failed");
  settle(jobs);
  const sim::JobRecord* rec = jobs.record(id);
  CHECK(rec->job.state == sim::JobState::completed);
  CHECK_FALSE(rec->first_error.has_value());
  CHECK(rec->errors.front() == "Error: measure  e1 failed:");
  CHECK(sim::result_vectors(*rec).size() == 1);
}

TEST_CASE("Final vector retrieval: every plot of the run is kept, the last as result_vectors",
          "[cap:simulation-analyses-and-results][req:Final vector retrieval]") {
  // Regression (M9 R13): a job kept only the run's last plot (SIM-RES-01,
  // SIM-RUN-03: op1 and tran1).
  FakeHost host;
  sim::JobManager jobs(options(host));
  const sim::JobId id = submit(jobs, "* op-tran");
  settle(jobs);
  const sim::JobRecord* rec = jobs.record(id);
  REQUIRE(rec->job.state == sim::JobState::completed);
  REQUIRE(rec->earlier_plots.size() == 1);
  CHECK(rec->earlier_plots.front().front().plot == "op3");
  const auto plots = sim::result_plots(*rec);
  REQUIRE(plots.size() == 2);
  CHECK(plots[0].size() == 1);
  CHECK(plots[1].front().name == "time");
  CHECK(sim::result_vectors(*rec).size() == 2);
  CHECK(sim::result_vectors(*rec).back().real == std::vector<double>{0.0, 0.9});
}

TEST_CASE("retain_vectors keeps only what a finished job's caller still needs",
          "[cap:simulation-sweeps][req:Run set storage]") {
  // R10-PERF-3 (M9 R13): a run set point's vectors are freed once its
  // retention and measurements are done.
  FakeHost host;
  sim::JobManager jobs(options(host));
  const sim::JobId id = submit(jobs, "* op-tran");
  CHECK_FALSE(jobs.retain_vectors(id, {}));  // not ended yet: nothing changes
  settle(jobs);
  const sim::JobRecord* rec = jobs.record(id);
  REQUIRE(sim::result_plots(*rec).size() == 2);
  std::vector<sim::Vector> scale{sim::result_vectors(*rec).front()};
  CHECK(jobs.retain_vectors(id, std::move(scale)));
  CHECK(rec->earlier_plots.empty());
  REQUIRE(sim::result_vectors(*rec).size() == 1);
  CHECK(sim::result_vectors(*rec).front().name == "time");
  CHECK(jobs.retain_vectors(id, {}));
  CHECK(sim::result_vectors(*rec).empty());
  CHECK(sim::result_plots(*rec).empty());
  CHECK(rec->job.state == sim::JobState::completed);
  CHECK_FALSE(jobs.retain_vectors("no-such-job", {}));
}

TEST_CASE("OSDI compact models: a descriptor module the engine lacks is logged and does not fail the job",
          "[cap:simulation-engine-embedding][req:OSDI compact models]") {
  // Regression (M9 R11 integration): with row R11-SIM-8's preload, every
  // sg13g2 job failed on an engine built without the modules, a resistor
  // deck included (SIMADV-CO-02).
  FakeHost host;
  sim::JobManager jobs(options(host));
  const sim::JobId id = submit(jobs, "* osdi-preload-missing");
  settle(jobs);
  const sim::JobRecord* rec = jobs.record(id);
  CHECK(rec->job.state == sim::JobState::completed);
  CHECK(std::find(rec->errors.begin(), rec->errors.end(),
                  "Error: OSDI model 'psp103' is not built into this app") != rec->errors.end());
}

TEST_CASE("A Warning line is logged and does not fail the job",
          "[cap:simulation-analyses-and-results][req:Job lifecycle]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  const sim::JobId id = submit(jobs, "* warning");
  settle(jobs);
  const sim::JobRecord* rec = jobs.record(id);
  CHECK(rec->job.state == sim::JobState::completed);
  CHECK(rec->errors == std::vector<std::string>{"Warning: singular matrix fixed"});
  // Regression: the log kept no stream, so log.txt could not write `E `.
  CHECK(rec->log == std::vector<sim::LogLine>{{true, "Warning: singular matrix fixed"}});
}

// Regression: only the last 50 error-stream lines were searched for `Error`,
// so 60 warnings after an Error line left the job `completed`.
TEST_CASE("An Error line followed by more than 50 warnings still fails the job",
          "[cap:simulation-analyses-and-results][req:Job lifecycle]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  const sim::JobId id = submit(jobs, "* error-then-warnings");
  settle(jobs);
  const sim::JobRecord* rec = jobs.record(id);
  CHECK(rec->job.state == sim::JobState::failed);
  CHECK(rec->errors.size() == 50);
  CHECK(has_code(*rec, "SIM-ENGINE-032", "Error: Timestep too small"));
  CHECK(rec->log.size() == 61);
}

// Regression: a run that produced no plot was `completed`.
TEST_CASE("A run that produces no plot fails the job",
          "[cap:simulation-analyses-and-results][req:Job lifecycle]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  const sim::JobId id = submit(jobs, "* noplot");
  const sim::JobId next = submit(jobs, "* ok");
  settle(jobs);
  const sim::JobRecord* rec = jobs.record(id);
  CHECK(rec->job.state == sim::JobState::failed);
  CHECK(has_code(*rec, "SIM-ENGINE-037", "the run produced no plot"));
  CHECK(jobs.state(next) == sim::JobState::completed);
  CHECK(host.started == 1);  // not a fault
}

TEST_CASE("Second job waits until the first reaches a final state",
          "[cap:simulation-engine-embedding][req:Single engine instance per address space]") {
  FakeHost host;
  sim::JobManager jobs(options(host));  // default inputs: one worker
  REQUIRE(jobs.workers() == 1);
  const sim::JobId a = submit(jobs, "* hold");
  const sim::JobId b = submit(jobs, "* ok");
  settle(jobs);
  CHECK(jobs.state(a) == sim::JobState::running);
  CHECK(jobs.state(b) == sim::JobState::queued);
  REQUIRE(jobs.cancel(a).ok());
  settle(jobs);
  CHECK(jobs.state(a) == sim::JobState::cancelled);
  CHECK(jobs.state(b) == sim::JobState::completed);
  CHECK(host.started == 1);  // a healthy engine is reused
}

TEST_CASE("Healthy engines are reused for later jobs",
          "[cap:simulation-engine-embedding][req:Crash containment on desktop]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  for (int i = 0; i < 10; ++i) {
    submit(jobs, "* ok");
  }
  settle(jobs);
  CHECK(host.started == 1);
  CHECK(host.loads == std::vector<std::uint64_t>(10, 1));
}

TEST_CASE("ngspice segmentation fault: the job fails and the next job runs in a new engine",
          "[cap:simulation-engine-embedding][req:Crash containment on desktop]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  const sim::JobId crashed = submit(jobs, "* segv");
  const sim::JobId next = submit(jobs, "* ok");
  settle(jobs);
  const sim::JobRecord* rec = jobs.record(crashed);
  CHECK(rec->job.state == sim::JobState::failed);
  CHECK(has_code(*rec, "SIM-ENGINE-030", "simulation engine terminated"));
  const sim::JobRecord* after = jobs.record(next);
  CHECK(after->job.state == sim::JobState::completed);
  CHECK(after->engine != rec->engine);
  CHECK(host.started == 2);
  CHECK(host.alive == 1);  // the crashed engine was discarded
  // The dead engine's late line reached neither job.
  CHECK(rec->errors.empty());
  CHECK(after->errors.empty());
}

TEST_CASE("Controlled exit replaces the worker and keeps the error lines",
          "[cap:simulation-engine-embedding][req:Crash containment on desktop]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  const sim::JobId failed = submit(jobs, "* exit");
  const sim::JobId next = submit(jobs, "* ok");
  settle(jobs);
  const sim::JobRecord* rec = jobs.record(failed);
  CHECK(rec->job.state == sim::JobState::failed);
  CHECK(has_code(*rec, "SIM-ENGINE-030", "simulation engine terminated"));
  CHECK(has_code(*rec, "SIM-ENGINE-032", "Error: unknown subckt: xinv"));
  CHECK(has_code(*rec, "SIM-ENGINE-032", "Error: ngspice.dll cannot recover"));
  CHECK(jobs.record(next)->engine == 2);
  CHECK(host.loads == std::vector<std::uint64_t>{1, 2});
}

TEST_CASE("Unrecoverable error: failed with the error lines, next job in a new worker, no reset",
          "[cap:simulation-engine-embedding][req:Cancellation and fault states]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  const sim::JobId failed = submit(jobs, "* exit");
  const sim::JobId next = submit(jobs, "* ok");
  settle(jobs);
  CHECK(jobs.state(failed) == sim::JobState::failed);
  CHECK(has_code(*jobs.record(failed), "SIM-ENGINE-032", "Error: unknown subckt: xinv"));
  CHECK(jobs.state(next) == sim::JobState::completed);
  // The faulted engine was destroyed, not reset and reused.
  CHECK(host.started == 2);
  CHECK(host.alive == 1);
}

TEST_CASE("An engine call that fails with a fault replaces the engine and keeps its cause once",
          "[cap:simulation-engine-embedding][req:Cancellation and fault states]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  const sim::JobId failed = submit(jobs, "* load-crash");
  const sim::JobId next = submit(jobs, "* ok");
  settle(jobs);
  const sim::JobRecord* rec = jobs.record(failed);
  CHECK(rec->job.state == sim::JobState::failed);
  CHECK(has_code(*rec, "SIM-ENGINE-030", "simulation engine terminated"));
  CHECK(has_code(*rec, "SIM-ENGINE-008", "simulation engine terminated: the worker was killed by signal 11"));
  CHECK(count_text(*rec, "Error: last words") == 1);  // regression: listed twice
  CHECK(jobs.record(next)->engine == 2);
  CHECK(jobs.record(next)->errors.empty());
}

// Regression: on_state(failed) faulted the job without the engine's own
// diagnostic, so the reason (signal, heartbeat, bad frame) was lost.
TEST_CASE("A fault event keeps the engine's reason",
          "[cap:simulation-engine-embedding][req:Crash containment on desktop]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  const sim::JobId failed = submit(jobs, "* killed");
  settle(jobs);
  const sim::JobRecord* rec = jobs.record(failed);
  CHECK(rec->job.state == sim::JobState::failed);
  CHECK(has_code(*rec, "SIM-ENGINE-008", "simulation engine terminated: the worker was killed by signal 11"));
  CHECK(has_code(*rec, "SIM-ENGINE-032", "Error: last words"));
  CHECK(count_text(*rec, "Error: last words") == 1);
}

TEST_CASE("R15-SIM-2: an armed worker kill fails only its run-set point, once",
          "[cap:simulation-monte-carlo][req:Parallel and sequential execution]") {
  FakeHost host;
  sim::JobManager jobs(options(host, kThreeWorkers));
  CHECK_FALSE(jobs.armed_worker_kill().has_value());
  jobs.arm_worker_kill(std::size_t{2});
  REQUIRE(jobs.armed_worker_kill() == std::optional<std::size_t>{2});
  const sim::JobId single = submit(jobs, "* ok");  // not a run-set point: never killed
  std::vector<sim::JobId> points;
  for (const char* id : {"rs1-p000001", "rs1-p000002", "rs1-p000012", "rs1-p3"}) {
    auto point = jobs.submit(deck("* ok"), sim::JobOptions{"tb", "tt", sim::JobId{id}});
    REQUIRE(point.ok());
    points.push_back(point.value());
  }
  settle(jobs);
  CHECK(jobs.state(single) == sim::JobState::completed);
  CHECK(jobs.state(points[0]) == sim::JobState::completed);
  const sim::JobRecord* killed = jobs.record(points[1]);
  REQUIRE(killed != nullptr);
  CHECK(killed->job.state == sim::JobState::failed);
  CHECK(has_code(*killed, "SIM-ENGINE-030", "simulation engine terminated"));
  CHECK(has_code(*killed, "SIM-ENGINE-008", "simulation engine terminated: the worker was killed by signal 9"));
  CHECK(jobs.state(points[2]) == sim::JobState::completed);  // -p000012 is not point 2
  CHECK(jobs.state(points[3]) == sim::JobState::completed);
  CHECK(host.kills == 1);
  CHECK_FALSE(jobs.armed_worker_kill().has_value());  // one-shot
  // The point re-submitted (a resume or `sim runset rerun`) runs normally.
  auto again = jobs.submit(deck("* ok"), sim::JobOptions{"tb", "tt", sim::JobId{"rs1-p000002"}});
  REQUIRE(again.ok());
  settle(jobs);
  CHECK(jobs.state(again.value()) == sim::JobState::completed);
  CHECK(host.kills == 1);
}

TEST_CASE("R15-SIM-2: a disarmed kill and an engine without a worker",
          "[cap:simulation-monte-carlo][req:Parallel and sequential execution]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  jobs.arm_worker_kill(std::size_t{0});
  jobs.arm_worker_kill(std::nullopt);
  auto point = jobs.submit(deck("* ok"), sim::JobOptions{"tb", "tt", sim::JobId{"rs1-p0"}});
  REQUIRE(point.ok());
  settle(jobs);
  CHECK(jobs.state(point.value()) == sim::JobState::completed);
  CHECK(host.kills == 0);
  // The default Engine::kill_worker (the in-process engine) refuses.
  struct NoWorker final : sim::Engine {
    void set_callbacks(sim::EngineCallbacks) override {}
    diag::Status load(const std::vector<std::string>&, const sim::LoadOptions&) override { return diag::Done{}; }
    diag::Status run() override { return diag::Done{}; }
    diag::Status pause() override { return diag::Done{}; }
    diag::Status resume() override { return diag::Done{}; }
    diag::Status cancel() override { return diag::Done{}; }
    diag::Outcome<std::vector<sim::Vector>> vectors() const override { return std::vector<sim::Vector>{}; }
  } engine;
  const diag::Status refused = engine.kill_worker();
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == "SIM-ENGINE-041");
}

// Regression: a deck the engine refused (SIM-ENGINE-009) was reported as a
// crash and the healthy worker was replaced.
TEST_CASE("A rejected deck fails the job with its error lines and keeps the engine",
          "[cap:simulation-engine-embedding][req:Crash containment on desktop]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  const sim::JobId failed = submit(jobs, "* load-reject");
  const sim::JobId next = submit(jobs, "* ok");
  settle(jobs);
  const sim::JobRecord* rec = jobs.record(failed);
  CHECK(rec->job.state == sim::JobState::failed);
  CHECK_FALSE(has_code(*rec, "SIM-ENGINE-030", "simulation engine terminated"));
  CHECK(has_code(*rec, "SIM-ENGINE-009", "the deck was not loaded"));
  CHECK(has_code(*rec, "SIM-ENGINE-032", "Error: unknown subckt: xinv"));
  CHECK(count_text(*rec, "Error: unknown subckt: xinv") == 1);
  CHECK(jobs.state(next) == sim::JobState::completed);
  CHECK(jobs.record(next)->errors.empty());  // the rejected deck's line stayed with its job
  CHECK(host.started == 1);
}

// Regression: a pause refused because the run had just ended was a fault, so
// a finished job became `failed` and its worker was replaced.
TEST_CASE("Pause after the run ended is refused and the job completes",
          "[cap:simulation-engine-embedding][req:Cancellation and fault states]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  const sim::JobId id = submit(jobs, "* hold");
  settle(jobs);
  REQUIRE(jobs.state(id) == sim::JobState::running);
  host.last->end_run();  // its `loaded` event is not applied yet
  const diag::Status paused = jobs.pause(id);
  REQUIRE_FALSE(paused.ok());
  CHECK(paused.error().code == "SIM-ENGINE-010");
  settle(jobs);
  CHECK(jobs.state(id) == sim::JobState::completed);
  CHECK(jobs.engines_started() == 1);
}

TEST_CASE("No engine host: the job fails as unavailable",
          "[cap:simulation-engine-embedding][req:Crash containment on desktop]") {
  sim::JobManager jobs;
  auto id = jobs.submit(deck("* ok"), sim::JobOptions{"tb", "tt", std::nullopt});
  REQUIRE(id.ok());
  settle(jobs);
  const sim::JobRecord* rec = jobs.record(id.value());
  CHECK(rec->job.state == sim::JobState::failed);
  REQUIRE_FALSE(rec->diagnostics.empty());
  CHECK(rec->diagnostics.front().code == "SIM-ENGINE-031");
  CHECK(rec->diagnostics.front().text == "simulation engine unavailable: no engine host");
}

TEST_CASE("Cancel, pause and resume follow the job states",
          "[cap:simulation-analyses-and-results][req:Job lifecycle]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  const sim::JobId running = submit(jobs, "* hold");
  const sim::JobId queued = submit(jobs, "* ok");
  settle(jobs);
  REQUIRE(jobs.pause(running).ok());
  settle(jobs);
  CHECK(jobs.state(running) == sim::JobState::paused);
  CHECK(jobs.pause(running).error().code == "SIM-ENGINE-035");
  REQUIRE(jobs.resume(running).ok());
  settle(jobs);
  CHECK(jobs.state(running) == sim::JobState::running);
  REQUIRE(jobs.cancel(queued).ok());
  CHECK(jobs.state(queued) == sim::JobState::cancelled);
  REQUIRE(jobs.cancel(running).ok());
  settle(jobs);
  CHECK(jobs.state(running) == sim::JobState::cancelled);
  CHECK(sim::result_vectors(*jobs.record(running)).size() == 1);  // the partial result
  CHECK(jobs.cancel(running).error().code == "SIM-ENGINE-035");
  CHECK(jobs.cancel("nope").error().code == "SIM-ENGINE-034");
  CHECK(host.loads.size() == 1);  // the cancelled queued job never reached the engine
  CHECK(jobs.active() == 0);
}

// Regression: the adapter halts a cancelled run and reports `paused`; the job
// stayed `paused` for ever and kept its worker.
TEST_CASE("Cancel a transient run: the halt ends the job as cancelled and frees the worker",
          "[cap:simulation-engine-embedding][req:Cancellation and fault states]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  const sim::JobId id = submit(jobs, "* hold");
  const sim::JobId next = submit(jobs, "* ok");
  settle(jobs);
  REQUIRE(jobs.cancel(id).ok());
  settle(jobs);
  CHECK(jobs.state(id) == sim::JobState::cancelled);
  CHECK(sim::result_vectors(*jobs.record(id)).size() == 1);
  CHECK(jobs.state(next) == sim::JobState::completed);
  CHECK(host.started == 1);
}

// Regression: cancelling a paused job sent no event, so it stayed `paused`.
TEST_CASE("Cancel a paused job: it ends at once as cancelled with the vectors of the pause",
          "[cap:simulation-engine-embedding][req:Cancellation and fault states]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  const sim::JobId id = submit(jobs, "* hold");
  const sim::JobId next = submit(jobs, "* ok");
  settle(jobs);
  REQUIRE(jobs.pause(id).ok());
  settle(jobs);
  REQUIRE(jobs.state(id) == sim::JobState::paused);
  REQUIRE(jobs.cancel(id).ok());
  CHECK(jobs.state(id) == sim::JobState::cancelled);
  CHECK(sim::result_vectors(*jobs.record(id)).size() == 1);
  settle(jobs);
  CHECK(jobs.state(next) == sim::JobState::completed);
  CHECK(host.started == 1);
}

TEST_CASE("Five corners on an 8-core Mac: three jobs at once, the next when one finishes",
          "[cap:simulation-engine-embedding][req:Multiple simulations and corner parallelism]") {
  FakeHost host;
  sim::JobManager jobs(options(host, kThreeWorkers));
  REQUIRE(jobs.workers() == 3);
  std::vector<sim::JobId> ids;
  for (const char* corner : {"tt", "ff", "ss", "fs", "sf"}) {
    ids.push_back(submit(jobs, "* hold", corner));
  }
  settle(jobs);
  CHECK(jobs.active() == 3);
  CHECK(jobs.state(ids[3]) == sim::JobState::queued);
  REQUIRE(jobs.cancel(ids[0]).ok());
  settle(jobs);
  CHECK(jobs.active() == 3);
  CHECK(jobs.state(ids[3]) == sim::JobState::running);
  CHECK(jobs.state(ids[4]) == sim::JobState::queued);
  CHECK(jobs.peak_active() == 3);
}

TEST_CASE("Setting cannot raise the pool: refused with the maximum, at most 3 jobs at once",
          "[cap:simulation-engine-embedding][req:Multiple simulations and corner parallelism]") {
  // Regression (round-0 follow-up): a setting above N must be refused with a
  // diagnostic giving the maximum, not silently ignored.
  FakeHost host;
  sim::PoolInputs pool = kThreeWorkers;
  pool.user_limit = 8;
  sim::JobManager jobs(options(host, pool));
  CHECK(jobs.workers() == 3);
  REQUIRE(jobs.pool_diagnostic().has_value());
  CHECK(jobs.pool_diagnostic()->code == "SIM-ENGINE-033");
  CHECK(jobs.pool_diagnostic()->text.find("maximum 3") != std::string::npos);
  for (int i = 0; i < 8; ++i) {
    submit(jobs, "* hold");
  }
  settle(jobs);
  CHECK(jobs.active() == 3);
  CHECK(jobs.peak_active() == 3);
  CHECK(host.started == 3);
}

TEST_CASE("Worker setting of zero: one job at a time, all complete",
          "[cap:simulation-engine-embedding][req:Multiple simulations and corner parallelism]") {
  FakeHost host;
  sim::PoolInputs pool = kThreeWorkers;
  pool.user_limit = 0;
  sim::JobManager jobs(options(host, pool));
  CHECK(jobs.workers() == 1);
  CHECK_FALSE(jobs.pool_diagnostic().has_value());
  std::vector<sim::JobId> ids;
  for (int i = 0; i < 5; ++i) {
    ids.push_back(submit(jobs, "* ok"));
  }
  settle(jobs);
  for (const sim::JobId& id : ids) {
    CHECK(jobs.state(id) == sim::JobState::completed);
  }
  CHECK(jobs.peak_active() == 1);
}

TEST_CASE("Single-core host: a 10-point sweep runs on one worker and completes",
          "[cap:simulation-engine-embedding][req:Multiple simulations and corner parallelism]") {
  FakeHost host;
  sim::JobManager jobs(options(host, sim::PoolInputs{1, 16 * kGiB, 4 * kGiB, std::nullopt}));
  CHECK(jobs.workers() == 1);
  std::vector<sim::JobId> ids;
  for (int i = 0; i < 10; ++i) {
    auto id = jobs.submit(deck("* ok"), sim::JobOptions{"tb", "tt", "sw-p" + std::to_string(i)});
    REQUIRE(id.ok());
    ids.push_back(id.value());
  }
  settle(jobs);
  for (const sim::JobId& id : ids) {
    CHECK(jobs.state(id) == sim::JobState::completed);
  }
  CHECK(jobs.peak_active() == 1);
}

TEST_CASE("Large post-layout deck limits the pool: the points run one at a time",
          "[cap:simulation-engine-embedding][req:Multiple simulations and corner parallelism]") {
  FakeHost host;
  sim::JobManager jobs(options(host, sim::PoolInputs{10, 16 * kGiB, 4 * kGiB + 300 * kMiB, std::nullopt}));
  CHECK(jobs.workers() == 1);
  for (int i = 0; i < 4; ++i) {
    submit(jobs, "* hold");
  }
  settle(jobs);
  CHECK(jobs.active() == 1);
}

TEST_CASE("Events posted from another thread are applied by poll",
          "[cap:simulation-engine-embedding][req:Engine threading model]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  const sim::JobId id = submit(jobs, "* thread");
  settle(jobs);
  CHECK(jobs.state(id) == sim::JobState::completed);
  CHECK(jobs.record(id)->log == std::vector<sim::LogLine>{{false, "from the engine thread"}});
}

// --- M9 R2 ---------------------------------------------------------------------------

// Regression (security, M9 R1 follow-up): state events were queued without a
// count limit, so a worker flooding state frames grew the queue until the
// next poll without bound (200000 events here).
TEST_CASE("A worker flooding state frames cannot grow the event queue and the job completes",
          "[cap:simulation-engine-embedding][req:Worker channel limits]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  const sim::JobId id = submit(jobs, "* flood");
  const sim::JobId next = submit(jobs, "* ok");
  settle(jobs);
  CHECK(jobs.peak_queued_events() <= sim::kMaxQueuedStateEvents + 8);
  CHECK(jobs.state(id) == sim::JobState::completed);
  CHECK(sim::result_vectors(*jobs.record(id)).size() == 1);
  CHECK(jobs.state(next) == sim::JobState::completed);
  CHECK(host.started == 1);
}

TEST_CASE("A fault inside a flood of state frames still replaces the worker",
          "[cap:simulation-engine-embedding][req:Worker channel limits]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  const sim::JobId id = submit(jobs, "* flood-fail");
  const sim::JobId next = submit(jobs, "* ok");
  settle(jobs);
  CHECK(jobs.peak_queued_events() <= sim::kMaxQueuedStateEvents + 8);
  CHECK(jobs.state(id) == sim::JobState::failed);
  CHECK(has_code(*jobs.record(id), "SIM-ENGINE-030", "simulation engine terminated"));
  CHECK(jobs.state(next) == sim::JobState::completed);
  CHECK(host.started == 2);
}

// Regression (security, M9 R2 review): poll() applied event batches until
// one pass found nothing, so a worker that kept sending frames held the
// owning thread inside poll() for as long as it sent.
TEST_CASE("poll() returns while a worker is still sending",
          "[cap:simulation-engine-embedding][req:Worker channel limits]") {
  FakeHost host;
  sim::JobManagerOptions o = options(host);
  // A worker that always has sent more by the time a batch is taken: each
  // taken batch is followed by a new line from the running job's engine.
  // Bounded at 1000 lines, so that a poll() without its own bound ends.
  std::size_t taken = 0;
  bool sending = false;
  o.on_events_taken = [&] {
    ++taken;
    if (sending && taken < 1000) {
      host.last->send_line("Note: still sending");
    }
  };
  sim::JobManager jobs(std::move(o));
  const sim::JobId id = submit(jobs, "* hold");
  settle(jobs);
  REQUIRE(jobs.state(id) == sim::JobState::running);
  sending = true;
  taken = 0;
  host.last->send_line("Note: first");
  jobs.poll();
  CHECK(taken == sim::kMaxPollPasses);
  sending = false;
  settle(jobs);
  REQUIRE(jobs.cancel(id).ok());
  settle(jobs);
  CHECK(jobs.state(id) == sim::JobState::cancelled);
}

// Regression (M9 R2 review): job ids were not checked, and a job id names
// the job's folder in the result store.
TEST_CASE("A job id that is not one safe path component is refused",
          "[cap:simulation-analyses-and-results][req:Job lifecycle]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  const auto bad_bench = jobs.submit(deck("* ok"), sim::JobOptions{"../../x", "tt", std::nullopt});
  REQUIRE_FALSE(bad_bench.ok());
  CHECK(bad_bench.error().code == "SIM-ENGINE-038");
  const auto bad_point = jobs.submit(deck("* ok"), sim::JobOptions{"tb", "tt", std::string{".."}});
  CHECK(bad_point.error().code == "SIM-ENGINE-038");
  const auto absolute = jobs.submit(deck("* ok"), sim::JobOptions{"tb", "tt", std::string{"/tmp/x"}});
  CHECK(absolute.error().code == "SIM-ENGINE-038");
  CHECK(jobs.submit(deck("* ok"), sim::JobOptions{"tb", "tt", std::string{"rs1-p0"}}).ok());
}

// M9 R1 follow-up: poll() ran the factory (the worker handshake) and the
// load on the owning thread, so a slow start blocked every other job.
TEST_CASE("A slow worker handshake does not block poll()",
          "[cap:simulation-engine-embedding][req:Engine threading model]") {
  FakeHost host;
  host.block_factory = true;
  host.close_gate();
  sim::JobManager jobs(options(host));
  const sim::JobId id = submit(jobs, "* ok");
  const auto before = std::chrono::steady_clock::now();
  jobs.poll();
  jobs.poll_for(std::chrono::milliseconds(20));
  CHECK(std::chrono::steady_clock::now() - before < std::chrono::seconds(5));
  CHECK(jobs.state(id) == sim::JobState::loading);
  CHECK(jobs.loading() == 1);
  host.open_gate();
  settle(jobs);
  CHECK(jobs.state(id) == sim::JobState::completed);
  CHECK(jobs.engines_started() == 1);
}

TEST_CASE("A slow deck load does not hold back a job on another worker",
          "[cap:simulation-engine-embedding][req:Engine threading model]") {
  FakeHost host;
  host.close_gate();
  sim::JobManager jobs(options(host, kThreeWorkers));
  const sim::JobId slow = submit(jobs, "* slow-load");
  const sim::JobId quick = submit(jobs, "* ok");
  for (int i = 0; i < 2000 && jobs.state(quick) != sim::JobState::completed; ++i) {
    jobs.poll_for(std::chrono::milliseconds(5));
  }
  CHECK(jobs.state(quick) == sim::JobState::completed);
  CHECK(jobs.state(slow) == sim::JobState::loading);
  host.open_gate();
  settle(jobs);
  CHECK(jobs.state(slow) == sim::JobState::completed);
}

TEST_CASE("Cancel during a load returns at once and the job ends cancelled without running",
          "[cap:simulation-analyses-and-results][req:Pause, resume and cancel]") {
  FakeHost host;
  host.close_gate();
  sim::JobManager jobs(options(host));
  const sim::JobId id = submit(jobs, "* slow-load");
  const sim::JobId next = submit(jobs, "* ok");
  jobs.poll();
  REQUIRE(jobs.state(id) == sim::JobState::loading);
  CHECK(jobs.pause(id).error().code == "SIM-ENGINE-035");
  REQUIRE(jobs.cancel(id).ok());  // the gate is closed: it cannot have waited for the load
  host.open_gate();
  settle(jobs);
  CHECK(jobs.state(id) == sim::JobState::cancelled);
  CHECK(jobs.state(next) == sim::JobState::completed);
  CHECK(host.runs == 1);     // only the next job ran
  CHECK(host.started == 1);  // the healthy engine was kept
}

TEST_CASE("Cancel after the run started but before the loader returned cancels the run",
          "[cap:simulation-engine-embedding][req:Cancellation and fault states]") {
  FakeHost host;
  host.close_gate();
  sim::JobManager jobs(options(host));
  const sim::JobId id = submit(jobs, "* slow-run");
  jobs.poll();
  for (int i = 0; i < 2000; ++i) {  // until the loader has called run()
    {
      const std::lock_guard lock{host.mutex};
      if (host.runs == 1) {
        break;
      }
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  REQUIRE(jobs.cancel(id).ok());
  host.open_gate();
  settle(jobs);
  CHECK(jobs.state(id) == sim::JobState::cancelled);
  CHECK(sim::result_vectors(*jobs.record(id)).size() == 1);  // the partial result
  CHECK(host.cancels == 1);
  CHECK(jobs.active() == 0);
}

TEST_CASE("The job's seed and the descriptor's initialisation commands reach Engine::load",
          "[cap:simulation-engine-embedding][req:Deterministic engine initialisation]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  sim::PreparedDeck d = deck("* ok");
  d.descriptor.init_commands = {"set ngbehavior=hsa"};
  auto id = jobs.submit(std::move(d), sim::JobOptions{"tb", "tt", std::nullopt, 42});
  REQUIRE(id.ok());
  settle(jobs);
  CHECK(jobs.state(id.value()) == sim::JobState::completed);
  CHECK(host.last_options.seed == 42);
  CHECK(host.last_options.init_commands == std::vector<std::string>{"set ngbehavior=hsa"});
}

TEST_CASE("Two analyses: op completed and tran at 50 percent is 0.75",
          "[cap:simulation-analyses-and-results][req:Progress reporting]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  sim::PreparedDeck d;
  d.lines = {"* progress", ".op", ".tran 1n 10n", ".end"};
  auto id = jobs.submit(std::move(d), sim::JobOptions{"tb", "tt", std::nullopt});
  REQUIRE(id.ok());
  settle(jobs);
  const sim::JobRecord* rec = jobs.record(id.value());
  CHECK(rec->job.state == sim::JobState::running);
  CHECK(rec->progress == 0.75);
  CHECK(rec->status == "tran");
  REQUIRE(jobs.cancel(id.value()).ok());
  settle(jobs);
}

// --- M9 R3: the job log cap and the result budget (Q-SIM-25, Q-SIM-16; approved 2026-11-27) ---

TEST_CASE("The job log keeps lines up to its cap and counts the dropped ones",
          "[cap:simulation-analyses-and-results][req:Job lifecycle]") {
  for (const auto& [cap, kept] : {std::pair<std::size_t, std::size_t>{300, 3}, {299, 2}}) {
    FakeHost host;
    sim::JobManagerOptions o = options(host);
    o.max_log_bytes = cap;  // at the cap (3 lines of 100 bytes) and one byte under it
    sim::JobManager jobs(std::move(o));
    CHECK_FALSE(jobs.limits_diagnostic().has_value());
    const sim::JobId id = submit(jobs, "* log");
    settle(jobs);
    const sim::JobRecord* rec = jobs.record(id);
    REQUIRE(rec != nullptr);
    CHECK(rec->job.state == sim::JobState::completed);
    CHECK(rec->log.size() == kept);
    CHECK(rec->log_bytes == kept * 100);
    CHECK(rec->log_dropped == 10 - kept);
  }
}

TEST_CASE("Job limit settings can be lowered but not raised past twice the default",
          "[cap:simulation-analyses-and-results][req:Job lifecycle]"
          "[cap:simulation-analyses-and-results][req:Saved vectors and memory budget]") {
  FakeHost host;
  SECTION("twice the defaults are accepted") {
    sim::JobManagerOptions o = options(host);
    o.max_log_bytes = 2 * sim::kMaxJobLogBytes;
    o.result_budget = 2 * sim::kDesktopResultBudget;
    sim::JobManager jobs(std::move(o));
    CHECK_FALSE(jobs.limits_diagnostic().has_value());
    CHECK(jobs.max_log_bytes() == 2 * sim::kMaxJobLogBytes);
    CHECK(jobs.result_budget() == 2 * sim::kDesktopResultBudget);
  }
  SECTION("above twice the default or zero is refused and the default is used") {
    sim::JobManagerOptions o = options(host);
    o.max_log_bytes = 2 * sim::kMaxJobLogBytes + 1;
    sim::JobManager raised(std::move(o));
    REQUIRE(raised.limits_diagnostic().has_value());
    CHECK(raised.limits_diagnostic()->code == "SIM-ENGINE-039");
    CHECK(raised.max_log_bytes() == sim::kMaxJobLogBytes);
    sim::JobManagerOptions z = options(host);
    z.result_budget = 0;
    sim::JobManager zero(std::move(z));
    REQUIRE(zero.limits_diagnostic().has_value());
    CHECK(zero.limits_diagnostic()->text.find("result budget 0 is refused") != std::string::npos);
    CHECK(zero.result_budget() == sim::kDesktopResultBudget);
  }
}

TEST_CASE("A new job manager has the default result budget of 4 GiB",
          "[cap:simulation-analyses-and-results][req:Saved vectors and memory budget]") {
  // Scenario "Default result budget" (R3-6): Linux and macOS, no setting.
  FakeHost host;
  sim::JobManager jobs(options(host));
  CHECK_FALSE(jobs.limits_diagnostic().has_value());
  CHECK(jobs.result_budget() == std::uint64_t{4294967296});
  CHECK(sim::kDesktopResultBudget == std::uint64_t{4294967296});
}

TEST_CASE("The iPadOS default result budget is 512 MiB",
          "[cap:simulation-analyses-and-results][req:Saved vectors and memory budget]") {
  // Scenario "Default result budget", iPadOS half (M9 R3 fix pass): the
  // default and the 2x ceiling follow the platform.
  CHECK(sim::default_result_budget(true) == std::uint64_t{536870912});
  CHECK(sim::default_result_budget(false) == sim::kDesktopResultBudget);
  // This test binary is a desktop build: the job manager uses the desktop
  // default and refuses more than twice it.
  CHECK(sim::kPlatformResultBudget == sim::kDesktopResultBudget);
  FakeHost host;
  sim::JobManagerOptions o = options(host);
  o.result_budget = 2 * sim::kPlatformResultBudget + 1;
  sim::JobManager jobs(std::move(o));
  REQUIRE(jobs.limits_diagnostic().has_value());
  CHECK(jobs.result_budget() == sim::kPlatformResultBudget);
}

TEST_CASE("A run whose streamed data passes the result budget fails and keeps its partial result",
          "[cap:simulation-analyses-and-results][req:Saved vectors and memory budget]") {
  // Regression (task 13.3 open item): the budget was only enforced by the
  // worker client as a fault after the final vectors; a streaming run went on.
  FakeHost host;
  sim::JobManagerOptions o = options(host);
  o.result_budget = 4000;  // the run streams 1000 values: 8000 bytes
  sim::JobManager jobs(std::move(o));
  const sim::JobId id = submit(jobs, "* stream");
  settle(jobs);
  const sim::JobRecord* rec = jobs.record(id);
  REQUIRE(rec != nullptr);
  CHECK(rec->job.state == sim::JobState::failed);
  CHECK(has_code(*rec, "SIM-RESULT-011", "result memory budget exceeded (8000 > 4000)"));
  CHECK(rec->budget_exceeded == 8000);
  CHECK(rec->partial);
  CHECK_FALSE(sim::result_vectors(*rec).empty());
  CHECK(host.cancels == 1);
  CHECK(jobs.engines_started() == 1);
  // The engine is healthy: the next job reuses it.
  const sim::JobId next = submit(jobs, "* ok");
  settle(jobs);
  CHECK(jobs.state(next) == sim::JobState::completed);
  CHECK(jobs.engines_started() == 1);
}

TEST_CASE("A streaming run within the result budget keeps running",
          "[cap:simulation-analyses-and-results][req:Saved vectors and memory budget]") {
  FakeHost host;
  sim::JobManagerOptions o = options(host);
  o.result_budget = 8000;  // exactly the streamed estimate: not exceeded
  sim::JobManager jobs(std::move(o));
  const sim::JobId id = submit(jobs, "* stream");
  settle(jobs);
  CHECK(jobs.state(id) == sim::JobState::running);
  REQUIRE(jobs.cancel(id).ok());
  settle(jobs);
  const sim::JobRecord* rec = jobs.record(id);
  REQUIRE(rec != nullptr);
  CHECK(rec->job.state == sim::JobState::cancelled);
  CHECK(rec->partial);
  CHECK(rec->budget_exceeded == 0);
}

TEST_CASE("Final vectors above the result budget fail the job with the budget diagnostic",
          "[cap:simulation-analyses-and-results][req:Saved vectors and memory budget]") {
  for (const auto& [budget, state] : {std::pair<std::uint64_t, sim::JobState>{16000, sim::JobState::completed},
                                      {15999, sim::JobState::failed}}) {
    FakeHost host;
    sim::JobManagerOptions o = options(host);
    o.result_budget = budget;
    sim::JobManager jobs(std::move(o));
    const sim::JobId id = submit(jobs, "* big");
    settle(jobs);
    const sim::JobRecord* rec = jobs.record(id);
    REQUIRE(rec != nullptr);
    CHECK(rec->job.state == state);
    CHECK(rec->partial == (state == sim::JobState::failed));
    CHECK(has_code(*rec, "SIM-RESULT-011", "result memory budget exceeded (16000 > 15999)") ==
          (state == sim::JobState::failed));
    CHECK(sim::result_vectors(*rec).size() == 1);
  }
}

// --- M9 R7 (SIMCORE) ---

// Regression: a deck without a descriptor (a raw deck with no PDK) reached
// the engine with no `set ngbehavior=` at all; "PDK initialisation
// commands" asks for `hsa` then.
TEST_CASE("A raw deck with no PDK is loaded with set ngbehavior=hsa",
          "[cap:simulation-netlist-preparation][req:PDK initialisation commands]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  auto id = jobs.submit(deck("* ok"), sim::JobOptions{"tb", "tt", std::nullopt});
  REQUIRE(id.ok());
  settle(jobs);
  CHECK(host.last_options.init_commands == std::vector<std::string>{"set ngbehavior=hsa"});
  // A descriptor's own value is sent once, after its other commands.
  sim::PreparedDeck d = deck("* ok");
  d.descriptor.init_commands = {"set ngbehavior=hs", "set skywaterpdk"};
  auto second = jobs.submit(std::move(d), sim::JobOptions{"tb", "tt", std::nullopt});
  REQUIRE(second.ok());
  settle(jobs);
  CHECK(host.last_options.init_commands == std::vector<std::string>{"set skywaterpdk", "set ngbehavior=hs"});
}

TEST_CASE("A job records when it started and when it finished",
          "[cap:simulation-analyses-and-results][req:Result storage]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  const sim::JobId id = submit(jobs, "* ok");
  CHECK_FALSE(jobs.record(id)->started.has_value());
  settle(jobs);
  const sim::JobRecord* rec = jobs.record(id);
  REQUIRE(rec->job.state == sim::JobState::completed);
  REQUIRE(rec->started.has_value());
  REQUIRE(rec->finished.has_value());
  CHECK(*rec->started <= *rec->finished);
  // A job cancelled while queued never started.
  sim::JobManager idle(options(host, sim::PoolInputs{1, 16 * kGiB, 4 * kGiB, std::nullopt}));
  const sim::JobId first = submit(idle, "* hold");
  settle(idle);
  const sim::JobId queued = submit(idle, "* ok", "ss");
  REQUIRE(idle.state(queued) == sim::JobState::queued);
  REQUIRE(idle.cancel(queued).ok());
  CHECK_FALSE(idle.record(queued)->started.has_value());
  CHECK(idle.record(queued)->finished.has_value());
  REQUIRE(idle.cancel(first).ok());
  settle(idle);
}

// --- Worker start before the first job (M9 R10, Q-SIM-31) ---

namespace {

/// settle() plus the warm starts, which loading() does not count.
void settle_warm(sim::JobManager& jobs) {
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
  while (std::chrono::steady_clock::now() < deadline) {
    jobs.poll_for(std::chrono::milliseconds(5));
    if (jobs.loading() == 0 && jobs.warming() == 0 && jobs.poll() == 0 && jobs.warming() == 0) {
      return;
    }
  }
  FAIL("the job manager did not settle");
}

std::uint64_t started(FakeHost& host) {
  const std::lock_guard lock{host.mutex};
  return host.started;
}

std::uint64_t alive(FakeHost& host) {
  const std::lock_guard lock{host.mutex};
  return host.alive;
}

FakeEngine* last_engine(FakeHost& host) {
  const std::lock_guard lock{host.mutex};
  return host.last;
}

}  // namespace

TEST_CASE("Worker start before the first job: every worker starts its engine before any job",
          "[cap:simulation-engine-embedding][req:Crash containment on desktop]") {
  FakeHost host;
  sim::JobManager jobs(options(host, kThreeWorkers));
  REQUIRE(jobs.workers() == 3);
  CHECK(jobs.prestart() == 3);
  settle_warm(jobs);
  CHECK(started(host) == 3);
  CHECK(jobs.engines_started() == 3);
  CHECK(jobs.loading() == 0);
  CHECK(jobs.prestart() == 0);  // every worker already has an engine
  const sim::JobId id = submit(jobs, "* ok");
  settle_warm(jobs);
  CHECK(jobs.state(id) == sim::JobState::completed);
  CHECK(started(host) == 3);  // the job ran in a pre-started engine
  const sim::JobRecord* rec = jobs.record(id);
  REQUIRE(rec != nullptr);
  CHECK(rec->engine >= 1);
  CHECK(rec->engine <= 3);
}

TEST_CASE("A job submitted while its worker is still starting waits for that start",
          "[cap:simulation-engine-embedding][req:Engine threading model]") {
  FakeHost host;
  host.block_factory = true;
  host.close_gate();
  sim::JobManager jobs(options(host));
  CHECK(jobs.prestart() == 1);
  const sim::JobId id = submit(jobs, "* ok");
  const auto before = std::chrono::steady_clock::now();
  jobs.poll();
  jobs.poll_for(std::chrono::milliseconds(20));
  CHECK(std::chrono::steady_clock::now() - before < std::chrono::seconds(5));  // poll() never waits for it
  CHECK(jobs.state(id) == sim::JobState::queued);
  CHECK(jobs.warming() == 1);
  host.open_gate();
  settle_warm(jobs);
  CHECK(jobs.state(id) == sim::JobState::completed);
  CHECK(started(host) == 1);  // no second engine was started for the job
}

TEST_CASE("A worker is replaced after jobs_per_engine jobs",
          "[cap:simulation-engine-embedding][req:Crash containment on desktop]") {
  FakeHost host;
  sim::JobManagerOptions o = options(host);
  o.jobs_per_engine = 2;
  sim::JobManager jobs(std::move(o));
  std::vector<sim::JobId> ids;
  for (int i = 0; i < 5; ++i) {
    ids.push_back(submit(jobs, "* ok"));
    settle(jobs);
  }
  for (const sim::JobId& id : ids) {
    CHECK(jobs.state(id) == sim::JobState::completed);
  }
  CHECK(started(host) == 3);  // jobs 1-2, 3-4 and 5
  CHECK(alive(host) == 1);    // the retired engines ended
  const std::lock_guard lock{host.mutex};
  CHECK(host.loads == std::vector<std::uint64_t>{1, 1, 2, 2, 3});
}

TEST_CASE("A retired worker is replaced by a pre-started one; 0 keeps the worker",
          "[cap:simulation-engine-embedding][req:Crash containment on desktop]") {
  FakeHost host;
  sim::JobManagerOptions o = options(host);
  o.jobs_per_engine = 1;
  sim::JobManager jobs(std::move(o));
  jobs.prestart();
  settle_warm(jobs);
  const sim::JobId first = submit(jobs, "* ok");
  settle_warm(jobs);
  CHECK(jobs.state(first) == sim::JobState::completed);
  CHECK(started(host) == 2);  // the next worker started before any job asked for it
  CHECK(jobs.loading() == 0);

  FakeHost kept_host;
  sim::JobManagerOptions k = options(kept_host);
  k.jobs_per_engine = 0;
  sim::JobManager kept(std::move(k));
  for (int i = 0; i < 3; ++i) {
    (void)submit(kept, "* ok");
    settle(kept);
  }
  CHECK(started(kept_host) == 1);
}

TEST_CASE("A pre-started worker that crashes or is killed while idle is replaced",
          "[cap:simulation-engine-embedding][req:Crash containment on desktop]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  jobs.prestart();
  settle_warm(jobs);
  FakeEngine* first = last_engine(host);
  REQUIRE(first != nullptr);
  REQUIRE(first->number() == 1);
  first->die();
  settle_warm(jobs);
  CHECK(started(host) == 2);  // replaced by a new pre-started engine
  CHECK(alive(host) == 1);    // the dead one was discarded
  const sim::JobId id = submit(jobs, "* ok");
  settle_warm(jobs);
  CHECK(jobs.state(id) == sim::JobState::completed);
  CHECK(started(host) == 2);
  const std::lock_guard lock{host.mutex};
  REQUIRE(host.loads.size() == 1);
  CHECK(host.loads[0] == 2);  // the job never touched the dead engine
}

TEST_CASE("After a job's fault the next pre-started worker is a new one",
          "[cap:simulation-engine-embedding][req:Crash containment on desktop]") {
  FakeHost host;
  sim::JobManager jobs(options(host));
  jobs.prestart();
  settle_warm(jobs);
  const sim::JobId crashed = submit(jobs, "* segv");
  settle_warm(jobs);
  CHECK(jobs.state(crashed) == sim::JobState::failed);
  CHECK(started(host) == 2);  // replaced at once, before the next job
  CHECK(alive(host) == 1);
  const sim::JobId next = submit(jobs, "* ok");
  settle_warm(jobs);
  CHECK(jobs.state(next) == sim::JobState::completed);
  const std::lock_guard lock{host.mutex};
  REQUIRE(host.loads.size() == 2);
  CHECK(host.loads[1] == 2);
}

TEST_CASE("A failing worker start is not retried without end",
          "[cap:simulation-engine-embedding][req:Crash containment on desktop]") {
  FakeHost host;
  sim::JobManagerOptions o = options(host);
  std::atomic<int> calls{0};
  o.make_engine = [&calls]() -> diag::Outcome<std::unique_ptr<sim::Engine>> {
    ++calls;
    return diag::make("SIM-ENGINE-031", "the worker could not be started");
  };
  sim::JobManager jobs(std::move(o));
  jobs.prestart();
  for (int i = 0; i < 20; ++i) {
    settle_warm(jobs);
  }
  CHECK(calls.load() == static_cast<int>(sim::kMaxWarmFailures));
  const sim::JobId id = submit(jobs, "* ok");  // a job still tries, and reports the cause
  settle_warm(jobs);
  CHECK(jobs.state(id) == sim::JobState::failed);
  const sim::JobRecord* rec = jobs.record(id);
  REQUIRE(rec != nullptr);
  CHECK(count_text(*rec, "the worker could not be started") == 1);
}

TEST_CASE("Pre-started workers belong to one session's manager and end with it",
          "[cap:simulation-engine-embedding][req:Crash containment on desktop]") {
  FakeHost host;
  sim::JobManager second(options(host));
  {
    sim::JobManager first(options(host));
    first.prestart();
    second.prestart();
    settle_warm(first);
    settle_warm(second);
    CHECK(started(host) == 2);  // one engine per manager, never shared
    CHECK(alive(host) == 2);
  }
  CHECK(alive(host) == 1);  // the first manager shut its worker down
  const sim::JobId id = submit(second, "* ok");
  settle_warm(second);
  CHECK(second.state(id) == sim::JobState::completed);
  CHECK(started(host) == 2);
}

TEST_CASE("Resizing or resetting the pool replaces the pre-started workers",
          "[cap:simulation-engine-embedding][req:Multiple simulations and corner parallelism]") {
  FakeHost host;
  sim::JobManager jobs(options(host, kThreeWorkers));
  jobs.prestart();
  REQUIRE(jobs.set_user_limit(1).ok());  // also while the starts are still running
  settle_warm(jobs);
  CHECK(jobs.workers() == 1);
  CHECK(alive(host) == 1);
  REQUIRE(jobs.reset_engines().ok());
  settle_warm(jobs);
  CHECK(alive(host) == 1);
  CHECK(started(host) == 4);  // the reset started a new engine
  const sim::JobId id = submit(jobs, "* ok");
  settle_warm(jobs);
  CHECK(jobs.state(id) == sim::JobState::completed);
}
