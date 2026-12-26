// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// sim::JobManager (task 5.5): the job queue, the worker pool and the fault
// policy of D-25 (a) over the Engine interface. See job_manager.hpp for the
// event rules.
//
// M9 R5 (SIMPROBE, additive): Job::dut from JobOptions::dut or the run set's
// DUT, Job::resistors from the deck at submit, Job::vectors when a job
// completes.
//
// Owner: SIMENG.

#include "hefesto/sim/engine/job_manager.hpp"

#include <algorithm>
#include <atomic>
#include <charconv>
#include <cstdint>
#include <memory>
#include <ctime>
#include <deque>
#include <map>
#include <optional>
#include <span>
#include <mutex>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>

#include "hefesto/sim/probe/resistor_edges.hpp"
#include "hefesto/sim/result/progress.hpp"
#include "sim/engine/job_manager_events.hpp"

namespace hefesto::sim {

namespace {

constexpr std::size_t kMaxErrorLines = 50;  // "Cancellation and fault states": the last 50 lines

std::string timestamp(std::chrono::system_clock::time_point when) {
  const std::time_t t = std::chrono::system_clock::to_time_t(when);
  std::tm local{};
#ifdef _WIN32
  localtime_s(&local, &t);
#else
  localtime_r(&t, &local);
#endif
  char buffer[32];
  const std::size_t n = std::strftime(buffer, sizeof buffer, "%Y%m%d-%H%M%S", &local);
  return std::string(buffer, n);
}

bool rerunnable(JobState state) noexcept {
  return state == JobState::failed || state == JobState::cancelled;
}

bool is_active(JobState state) noexcept {
  return state == JobState::loading || state == JobState::running || state == JobState::paused;
}

// The refusals of a healthy engine (worker_engine.cpp): the deck was
// rejected, a command was rejected, or the engine was busy; since M9 R15 also
// an engine without a worker process refusing `sim engine kill`
// (SIM-ENGINE-041). Every other error of an Engine call is a fault.
bool is_fault(const diag::Diagnostic& error) noexcept {
  return error.code != "SIM-ENGINE-009" && error.code != "SIM-ENGINE-010" && error.code != "SIM-ENGINE-011" &&
         error.code != "SIM-ENGINE-041";
}

// M9 R3 (D18): a limit setting is refused at zero or above twice its default.
template <typename T>
std::optional<diag::Diagnostic> check_limit(std::string_view name, T value, T fallback) {
  if (value != 0 && value <= fallback * 2) {
    return std::nullopt;
  }
  return diag::make("SIM-ENGINE-039", std::string{name} + " " + std::to_string(value) +
                                          " is refused: it must be between 1 and twice the default " +
                                          std::to_string(fallback));
}

// What the final vectors cost against the result budget ("Saved vectors and
// memory budget": 8 bytes per point, 16 when complex).
std::uint64_t result_cost(const std::vector<Vector>& vectors) {
  std::uint64_t cost = 0;
  for (const Vector& v : vectors) {
    const std::uint64_t points = v.real.size();
    cost += points * (v.complex ? 16U : 8U);
  }
  return cost;
}

// Every plot of a record's result (M9 R13).
std::uint64_t result_cost(const JobRecord& rec) {
  std::uint64_t cost = result_cost(rec.vectors);
  for (const std::vector<Vector>& plot : rec.earlier_plots) {
    cost += result_cost(plot);
  }
  return cost;
}

// M9 R13 ("Final vector retrieval"): a run's final vectors hold every plot
// it created, oldest first, each plot's vectors together (Vector::plot). The
// last plot's go to JobRecord::vectors, as before; the others, one group per
// plot, to JobRecord::earlier_plots.
void split_plots(JobRecord& rec, std::vector<Vector> all) {
  rec.earlier_plots.clear();
  std::size_t last = all.size();
  while (last > 0 && all[last - 1].plot == all.back().plot) {
    --last;
  }
  for (std::size_t i = 0; i < last; ++i) {
    if (rec.earlier_plots.empty() || rec.earlier_plots.back().front().plot != all[i].plot) {
      rec.earlier_plots.emplace_back();
    }
    rec.earlier_plots.back().push_back(std::move(all[i]));
  }
  all.erase(all.begin(), all.begin() + static_cast<std::ptrdiff_t>(last));
  rec.vectors = std::move(all);
}

// The first line of a diagnostic: WorkerEngine appends the engine's last
// error-stream lines, which the job record already holds.
diag::Diagnostic first_line(diag::Diagnostic d) {
  if (const std::size_t nl = d.text.find('\n'); nl != std::string::npos) {
    d.text.resize(nl);
  }
  return d;
}

// The engine's two lines answering one of the `osdi <module>.osdi` commands
// that job_load_options sends for the PDK descriptor's modules when the
// engine was built without that module (the default engine build has none):
// `Error: OSDI model '<m>' is not built into this app` and `Error: Library
// <m>.osdi couldn't be loaded!`. A deck cannot send `osdi` itself (Q-SIM-9),
// so these lines only answer that preload: they are logged and do not fail
// the job; a deck that uses the module's model still fails on its unknown
// model type (M9 R11 integration, row R11-SIM-8).
bool is_missing_builtin_osdi(std::string_view line) noexcept {
  return (line.starts_with("Error: OSDI model '") && line.ends_with("' is not built into this app")) ||
         (line.starts_with("Error: Library ") && line.ends_with(".osdi couldn't be loaded!"));
}

// A `.meas` statement that cannot be evaluated: ngspice prints
// `Error: measure  <name> failed:` (or another `Error: measure ...` line)
// after the analysis ended, and the measurement has no value. The run
// itself succeeded, so the line is logged and does not fail the job (M9 R13,
// row R13-SIM-1; SIMADV-MEAS-04).
bool is_measure_failure(std::string_view line) noexcept {
  return line.starts_with("Error: measure ");
}

// "Convergence failure": an error-stream line that fails the job. ngspice
// starts most with `Error`, but a transient that stops on a too-small step
// prints `doAnalyses: TRAN:  Timestep too small; ...` and then
// `run simulation(s) aborted`, with no `Error` line (M9 R11, SIM-RES-03).
bool is_failure_line(std::string_view line) noexcept {
  return (line.starts_with("Error") && !is_missing_builtin_osdi(line) && !is_measure_failure(line)) ||
         line.find("Timestep too small") != std::string_view::npos || line == "run simulation(s) aborted";
}

// A module name the engine may be given: letters, digits and `_` (a
// descriptor from the PDK store could hold anything).
bool is_module_name(std::string_view name) noexcept {
  return !name.empty() && std::all_of(name.begin(), name.end(), [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
  });
}

}  // namespace

// M9 R11 (task 20.2; simulation-engine-embedding "OSDI compact models"; row
// R11-SIM-8): the PDK initialisation commands, then, when the
// descriptor names OSDI modules (sg13g2: the six its `.spiceinit` loads),
// `set hefesto_osdi_static_only` and `osdi <module>.osdi` for each, which the
// engine resolves to its built-in module by basename and never to a file. A
// name other than letters, digits and `_` is left out (the deck then fails
// on its unknown model).
LoadOptions job_load_options(const ModelDescriptor& descriptor, std::uint32_t seed) {
  LoadOptions out{engine_init_commands(descriptor), seed};
  if (descriptor.osdi.empty()) {
    return out;
  }
  out.init_commands.emplace_back("set hefesto_osdi_static_only");
  for (const std::string& module : descriptor.osdi) {
    if (is_module_name(module)) {
      out.init_commands.push_back("osdi " + module + ".osdi");
    }
  }
  return out;
}

namespace {

// M9 R11 (VIEWS): the points a running job streams, appended on the
// engine's thread and moved into JobRecord::live by poll(). `pending` has
// one entry per vector streamed since the last reset, in first-streamed
// order, holding the values not yet moved; `kept` counts every value kept
// per vector since that reset (R10-SHELL-2's cap).
class LiveBuffer {
 public:
  void add(std::string_view vector, double value) {
    std::lock_guard lock{mutex_};
    auto it = index_.find(vector);
    if (it == index_.end()) {
      it = index_.emplace(std::string{vector}, pending_.size()).first;
      pending_.push_back(Vector{std::string{vector}, scale_type(vector, pending_.empty()), false, {}, {}});
      kept_.push_back(0);
    }
    if (kept_[it->second] >= kMaxLivePoints) {
      ++dropped_;
      fresh_ = true;  // the count reaches LivePoints::dropped on the next drain
      return;
    }
    ++kept_[it->second];
    pending_[it->second].real.push_back(value);
    fresh_ = true;
  }

  void reset() {
    std::lock_guard lock{mutex_};
    index_.clear();
    pending_.clear();
    kept_.clear();
    reset_ = true;
    fresh_ = true;
  }

  /// Moves what arrived since the last call into `live`; false when nothing did.
  bool drain(LivePoints& live) {
    std::lock_guard lock{mutex_};
    if (!fresh_) {
      return false;
    }
    if (reset_) {
      live.vectors.clear();
      ++live.resets;
      reset_ = false;
    }
    for (std::size_t i = 0; i < pending_.size(); ++i) {
      if (i == live.vectors.size()) {
        live.vectors.push_back(Vector{pending_[i].name, pending_[i].type, false, {}, {}});
      }
      std::vector<double>& values = live.vectors[i].real;
      values.insert(values.end(), pending_[i].real.begin(), pending_[i].real.end());
      pending_[i].real.clear();
    }
    live.dropped += dropped_;
    dropped_ = 0;
    ++live.serial;
    fresh_ = false;
    return true;
  }

 private:
  static std::string scale_type(std::string_view name, bool first) {
    if (first && (name == "time" || name == "frequency")) {
      return std::string{name};
    }
    return {};
  }

  std::mutex mutex_;
  std::map<std::string, std::size_t, std::less<>> index_;
  std::vector<Vector> pending_;
  std::vector<std::size_t> kept_;
  std::uint64_t dropped_ = 0;
  bool reset_ = false;
  bool fresh_ = false;
};

}  // namespace

struct JobManager::Impl {
  // What a loader thread hands back; written by the loader before it posts
  // `started`, read by the owning thread after joining it.
  struct Loader {
    std::thread thread;
    std::atomic<bool> cancel{false};
    std::unique_ptr<Engine> made;                 // a new engine from the factory
    std::optional<diag::Diagnostic> unavailable;  // the factory failed
    std::optional<diag::Diagnostic> error;        // load or run failed
    bool ran = false;                             // run() was called and succeeded
    bool warm = false;                            // M9 R10: a prestart (no job): only the factory
    bool kill = false;                            // M9 R15 (R15-SIM-2): kill the worker after the load
  };

  struct Slot {
    std::unique_ptr<Engine> engine;
    std::uint64_t generation = 0;  // of the job's connection; 0 = none
    std::uint64_t engine_number = 0;
    std::optional<std::size_t> job;
    bool saw_running = false;
    bool cancel_requested = false;
    bool halted = false;                 // the engine reported `paused` and was not resumed since
    std::unique_ptr<Loader> loader;      // set while the job loads
    std::vector<EngineState> deferred;   // state events that arrived while it loaded
    bool failed_while_loading = false;   // a deferred `failed`: later events of the dead engine are dropped
    /// M9 R3: values streamed through on_data by the job's run (the
    /// callback counts them on the engine's thread).
    std::shared_ptr<std::atomic<std::uint64_t>> streamed;
    /// M9 R11 (VIEWS): the job's streamed points not yet in JobRecord::live.
    std::shared_ptr<LiveBuffer> live;
    std::uint64_t over_budget = 0;       // the estimate that passed the budget; 0 = within it
    bool unused = false;                 // M9 R10: a pre-started engine that has run no job yet
    std::uint32_t jobs_run = 0;          // jobs the current engine has run (kJobsPerEngine)
  };

  /// Deferred states kept per loading job before they are coalesced.
  static constexpr std::size_t kMaxDeferredStates = 64;

  JobManagerOptions options;
  std::uint32_t workers = 1;
  std::optional<diag::Diagnostic> pool_diagnostic;
  std::optional<diag::Diagnostic> limits_diagnostic;  // M9 R3: SIM-ENGINE-039
  std::deque<JobRecord> records;         // stable addresses for record()
  std::deque<PreparedDeck> decks;        // by record index; released once handed to the loader
  std::deque<ProgressTracker> trackers;  // by record index
  /// Q-SIM-40: by record index, until the job starts (stream_points).
  std::deque<std::function<void(std::span<const Vector>, std::size_t, double)>> point_sinks;
  std::map<JobId, std::size_t, std::less<>> index;
  std::deque<std::size_t> queue;
  std::vector<Slot> slots;
  EventQueue events;
  std::uint64_t generations = 0;
  std::uint64_t engines = 0;
  std::size_t active = 0;  // jobs in loading, running or paused
  std::size_t peak = 0;
  bool prestarting = false;          // M9 R10 (Q-SIM-31): prestart() was called
  std::uint32_t warm_failures = 0;   // pre-started engines that failed in a row
  std::optional<std::size_t> kill_point;  // M9 R15 (R15-SIM-2): the armed `sim engine kill` point

  explicit Impl(JobManagerOptions opts) : options(std::move(opts)) {
    auto size = worker_pool_size(options.pool);
    if (size.ok()) {
      workers = size.value();
    } else {
      workers = max_worker_pool_size(options.pool);
      pool_diagnostic = size.error();
    }
    slots.resize(workers);
    check_limits();
  }

  /// M9 R3: a refused limit setting falls back to its default.
  void check_limits() {
    if (auto refused = check_limit("job log limit", options.max_log_bytes, kMaxJobLogBytes)) {
      options.max_log_bytes = kMaxJobLogBytes;
      limits_diagnostic = std::move(refused);
    }
    if (auto refused = check_limit("result budget", options.result_budget, kPlatformResultBudget)) {
      options.result_budget = kPlatformResultBudget;
      limits_diagnostic = std::move(refused);
    }
  }

  ~Impl() {
    // Loaders first (they use the engines), then the engines: their reader
    // threads may still post events.
    for (Slot& slot : slots) {
      if (slot.loader) {
        slot.loader->cancel = true;
        slot.loader->thread.join();
      }
    }
    // Every worker is told to end first, so the workers' exits overlap one
    // another and the freeing of the results here (M9 R10 sim-bench: ~3 ms
    // each for a 40 MB result), then each is waited for.
    for (Slot& slot : slots) {
      if (slot.engine) {
        slot.engine->begin_close();
      }
    }
    records.clear();
    for (Slot& slot : slots) {
      slot.engine.reset();
      slot.loader.reset();
    }
  }

  Impl(const Impl&) = delete;
  Impl& operator=(const Impl&) = delete;
  Impl(Impl&&) = delete;
  Impl& operator=(Impl&&) = delete;

  [[nodiscard]] std::chrono::system_clock::time_point now() const {
    return options.now ? options.now() : std::chrono::system_clock::now();
  }

  [[nodiscard]] diag::Outcome<JobId> make_id(const JobOptions& opts) const {
    JobId id = opts.run_set_point.value_or(timestamp(now()) + "-" + opts.testbench + "-" + opts.corner);
    // M9 R2 review: the id becomes a folder name of the result store (with
    // room for a collision suffix).
    if (!is_safe_job_id(id) || !is_safe_job_id(id + "-99999")) {
      return diag::make("SIM-ENGINE-038", "job id '" + id + "' is not a single safe path component");
    }
    if (opts.run_set_point) {
      // M9 R3: a point that ended without a completed result may run again
      // under its id ("Run set execution": resuming runs exactly those).
      const auto it = index.find(id);
      if (it != index.end() && !rerunnable(records[it->second].job.state)) {
        return diag::make("SIM-ENGINE-036", "job " + id + " already exists");
      }
      return id;
    }
    const JobId base = id;
    for (std::size_t n = 2; index.contains(id); ++n) {
      id = base + "-" + std::to_string(n);
    }
    return id;
  }

  void set_state(JobRecord& rec, JobState state) {
    if (is_active(rec.job.state)) {
      --active;
    }
    if (is_active(state)) {
      ++active;
    }
    rec.job.state = state;
    peak = std::max(peak, active);
    // M9 R7 (job.json `started`, `finished`).
    if (state == JobState::preparing) {
      rec.started = now();
    } else if (state == JobState::completed || state == JobState::failed || state == JobState::cancelled) {
      rec.finished = now();
      // M9 R11: the final vectors replace the streamed points.
      if (!rec.live.vectors.empty()) {
        rec.live.vectors = {};
        ++rec.live.serial;
      }
    }
  }

  [[nodiscard]] std::optional<std::size_t> slot_of(std::size_t job) const {
    for (std::size_t i = 0; i < slots.size(); ++i) {
      if (slots[i].job == job) {
        return i;
      }
    }
    return std::nullopt;
  }

  [[nodiscard]] std::size_t loading() const noexcept {
    return static_cast<std::size_t>(std::count_if(
        slots.begin(), slots.end(), [](const Slot& slot) { return slot.loader != nullptr && !slot.loader->warm; }));
  }

  [[nodiscard]] std::size_t warming() const noexcept {
    return static_cast<std::size_t>(std::count_if(
        slots.begin(), slots.end(), [](const Slot& slot) { return slot.loader != nullptr && slot.loader->warm; }));
  }

  // --- pre-started workers (M9 R10, Q-SIM-31) ---

  /// Starts an engine for slot `s` on a loader thread with no job. Its
  /// callbacks carry only on_state, so the hello's job-log lines (the
  /// confinement notes) stay in the engine's backlog for the first job,
  /// and a fault of the idle engine reaches apply() and replaces it.
  void warm(std::size_t s) {
    Slot& slot = slots[s];
    slot.generation = ++generations;
    slot.deferred.clear();
    slot.failed_while_loading = false;
    slot.loader = std::make_unique<Loader>();
    slot.loader->warm = true;
    EventQueue* queue_ptr = &events;
    EngineCallbacks callbacks;
    callbacks.on_state = [queue_ptr, s, generation = slot.generation](EngineState state) {
      queue_ptr->post(EngineEvent{s, generation, EngineEvent::Kind::state, {}, state});
    };
    slot.loader->thread = std::thread([this, loader = slot.loader.get(), callbacks = std::move(callbacks), s,
                                       generation = slot.generation]() mutable {
      if (Engine* engine = make_engine(*loader); engine != nullptr) {
        engine->set_callbacks(std::move(callbacks));
      }
      events.post(EngineEvent{s, generation, EngineEvent::Kind::started, {}, EngineState::idle});
    });
  }

  /// Warm-starts every idle slot without an engine. Returns the starts begun.
  std::size_t warm_idle() {
    if (!prestarting || !options.make_engine || warm_failures >= kMaxWarmFailures) {
      return 0;
    }
    std::size_t begun = 0;
    for (std::size_t s = 0; s < slots.size(); ++s) {
      if (!slots[s].engine && !slots[s].loader && !slots[s].job) {
        warm(s);
        ++begun;
      }
    }
    return begun;
  }

  /// A warm start of slot `s` ended: keep its engine unless the factory
  /// failed or the engine faulted while it started.
  void on_warmed(std::size_t s) {
    Slot& slot = slots[s];
    const std::unique_ptr<Loader> loader = std::move(slot.loader);
    loader->thread.join();
    const bool failed = slot.failed_while_loading || loader->made == nullptr;
    slot.failed_while_loading = false;
    if (failed) {
      ++warm_failures;
      slot.generation = 0;  // late events of the discarded engine are dropped
      return;               // `loader` and its engine end here
    }
    slot.engine = std::move(loader->made);
    slot.engine_number = ++engines;
    slot.unused = true;
    slot.jobs_run = 0;
  }

  /// Joins every warm start (used before the pool is resized or reset).
  void settle_warm_starts() {
    for (std::size_t s = 0; s < slots.size(); ++s) {
      if (slots[s].loader && slots[s].loader->warm) {
        on_warmed(s);
      }
    }
  }

  /// Events of a slot with no job: a warm start's end, or a fault of an
  /// idle (pre-started or reused) engine, which is replaced.
  void apply_idle(std::size_t s, const EngineEvent& event) {
    Slot& slot = slots[s];
    const bool fault_event = event.kind == EngineEvent::Kind::state && event.state == EngineState::failed;
    if (slot.loader) {
      if (event.kind == EngineEvent::Kind::started) {
        on_warmed(s);
      } else if (fault_event) {
        slot.failed_while_loading = true;  // the engine is dropped when its start ends
      }
      return;
    }
    if (fault_event) {
      if (slot.unused) {
        ++warm_failures;
      }
      fault(s, std::nullopt);  // an idle engine that failed is replaced too
    }
  }

  // --- starting jobs ---

  EngineCallbacks callbacks_for(std::size_t s, std::uint64_t generation,
                                std::function<void(std::span<const Vector>, std::size_t, double)> points = {}) {
    EventQueue* queue_ptr = &events;
    std::shared_ptr<std::atomic<std::uint64_t>> streamed = slots[s].streamed;
    std::shared_ptr<LiveBuffer> live = slots[s].live;
    EngineCallbacks callbacks;
    callbacks.on_output = [queue_ptr, s, generation](std::string_view line) {
      queue_ptr->post(EngineEvent{s, generation, EngineEvent::Kind::output, std::string{line}, EngineState::idle});
    };
    callbacks.on_error = [queue_ptr, s, generation](std::string_view line) {
      queue_ptr->post(EngineEvent{s, generation, EngineEvent::Kind::error, std::string{line}, EngineState::idle});
    };
    callbacks.on_state = [queue_ptr, s, generation](EngineState state) {
      queue_ptr->post(EngineEvent{s, generation, EngineEvent::Kind::state, {}, state});
    };
    callbacks.on_progress = [queue_ptr, s, generation](std::string_view status, double point) {
      EngineEvent event{s, generation, EngineEvent::Kind::progress, std::string{status}, EngineState::idle};
      event.point = point;
      queue_ptr->post(std::move(event));
    };
    callbacks.on_vectors_reset = [live] { live->reset(); };
    callbacks.on_data = [queue_ptr, s, generation, streamed, live](std::string_view vector, double value) {
      streamed->fetch_add(1, std::memory_order_relaxed);
      live->add(vector, value);
      if (vector == "time") {  // the transient scale ("Progress reporting")
        EngineEvent event{s, generation, EngineEvent::Kind::scale, {}, EngineState::idle};
        event.point = value;
        queue_ptr->post(std::move(event));
      }
    };
    callbacks.on_points = std::move(points);
    return callbacks;
  }

  /// The loader thread: the factory (when the slot has no engine), the
  /// callbacks, load and run; then `started`. It touches only `loader`,
  /// `engine` and the event queue.
  /// The factory on the loader thread; nullptr (and `loader.unavailable`) on failure.
  Engine* make_engine(Loader& loader) const {
    diag::Outcome<std::unique_ptr<Engine>> made = options.make_engine();
    if (made.ok() && made.value() != nullptr) {
      loader.made = std::move(made.value());
      return loader.made.get();
    }
    loader.unavailable = made.ok() ? diag::make("SIM-ENGINE-031", "the engine host returned no engine") : made.error();
    return nullptr;
  }

  void load_job(Loader& loader, Engine* engine, EngineCallbacks callbacks, std::size_t s, std::uint64_t generation,
                const std::vector<std::string>& lines, const LoadOptions& load_options) {
    if (engine == nullptr) {
      engine = make_engine(loader);
    }
    if (engine != nullptr) {
      engine->set_callbacks(std::move(callbacks));
      diag::Status status = loader.cancel ? diag::Status{diag::Done{}} : engine->load(lines, load_options);
      if (status.ok() && loader.kill && !loader.cancel) {
        status = engine->kill_worker();  // a fault: the job fails as after a crash
      }
      if (status.ok() && !loader.cancel) {
        status = engine->run();
        loader.ran = status.ok();
      }
      if (!status.ok()) {
        loader.error = status.error();
      }
    }
    events.post(EngineEvent{s, generation, EngineEvent::Kind::started, {}, EngineState::idle});
  }

  void start(std::size_t s, std::size_t job) {
    JobRecord& rec = records[job];
    Slot& slot = slots[s];
    if (!options.make_engine && !slot.engine) {
      rec.diagnostics.push_back(diag::make("SIM-ENGINE-031", "simulation engine unavailable: no engine host"));
      set_state(rec, JobState::failed);
      decks[job] = PreparedDeck{};
      return;
    }
    slot.job = job;
    if (slot.unused) {
      warm_failures = 0;  // a pre-started engine took a job
    }
    slot.unused = false;
    slot.saw_running = false;
    slot.cancel_requested = false;
    slot.halted = false;
    slot.deferred.clear();
    slot.failed_while_loading = false;
    slot.streamed = std::make_shared<std::atomic<std::uint64_t>>(0);
    slot.live = std::make_shared<LiveBuffer>();
    slot.over_budget = 0;
    slot.generation = ++generations;  // per job: late events of the last job are dropped
    rec.engine = slot.engine_number;
    set_state(rec, JobState::preparing);
    trackers[job] = ProgressTracker{analyses_of(decks[job].lines)};
    set_state(rec, JobState::loading);
    // M9 R7: "PDK initialisation commands", `set ngbehavior=<v>` exactly once;
    // M9 R11: then the descriptor's built-in OSDI modules (job_load_options).
    LoadOptions load_options = job_load_options(decks[job].descriptor, rec.options.seed);
    std::vector<std::string> lines = std::move(decks[job].lines);
    decks[job] = PreparedDeck{};
    slot.loader = std::make_unique<Loader>();
    slot.loader->kill = take_kill(rec.options);
    slot.loader->thread =
        std::thread([this, loader = slot.loader.get(), engine = slot.engine.get(),
                     callbacks = callbacks_for(s, slot.generation, std::exchange(point_sinks[job], {})), s,
                     generation = slot.generation,
                     lines = std::move(lines), load_options = std::move(load_options)]() mutable {
          load_job(*loader, engine, std::move(callbacks), s, generation, lines, load_options);
        });
  }

  /// M9 R15 (R15-SIM-2): true, and disarmed, when the armed kill names the
  /// run-set point this job runs (its id ends in `-p<index>`, the index
  /// zero-padded by point_job_id).
  bool take_kill(const JobOptions& job) {
    if (!kill_point || !job.run_set_point || point_index(*job.run_set_point) != kill_point) {
      return false;
    }
    kill_point.reset();
    return true;
  }

  /// The decimal index after the last `-p` of a run-set point id, or nullopt.
  static std::optional<std::size_t> point_index(std::string_view id) {
    const std::size_t at = id.rfind("-p");
    if (at == std::string_view::npos) {
      return std::nullopt;
    }
    const std::string_view digits = id.substr(at + 2);
    std::size_t value = 0;
    const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), value);
    if (error != std::errc{} || end != digits.data() + digits.size()) {
      return std::nullopt;
    }
    return value;
  }

  /// The loader of slot `s` ended: keep its engine, then end the job or
  /// apply the states held back during the load.
  void on_started(std::size_t s) {
    Slot& slot = slots[s];
    const std::unique_ptr<Loader> loader = std::move(slot.loader);
    loader->thread.join();
    if (loader->made) {
      slot.engine = std::move(loader->made);
      slot.engine_number = ++engines;
      slot.jobs_run = 0;
    }
    const std::size_t job = *slot.job;
    JobRecord& rec = records[job];
    rec.engine = slot.engine_number;
    const std::vector<EngineState> deferred = std::exchange(slot.deferred, {});
    if (loader->unavailable) {
      end_unstarted(s, rec, "simulation engine unavailable: " + loader->unavailable->text);
      return;
    }
    if (loader->error) {
      start_failed(s, job, std::move(*loader->error), deferred);
      return;
    }
    if (slot.cancel_requested && !loader->ran) {
      end_unstarted(s, rec, {});
      return;
    }
    if (slot.cancel_requested && !cancel_run(s)) {
      return;  // the cancel faulted the engine
    }
    replay(s, deferred);
  }

  /// The job ends before its run started: `cancelled` after cancel, else
  /// `failed` with `reason` (SIM-ENGINE-031). The worker is free again.
  void end_unstarted(std::size_t s, JobRecord& rec, const std::string& reason) {
    if (slots[s].cancel_requested) {
      set_state(rec, JobState::cancelled);
    } else {
      rec.diagnostics.push_back(diag::make("SIM-ENGINE-031", reason));
      set_state(rec, JobState::failed);
    }
    slots[s].job.reset();
  }

  /// A cancel that arrived while the job loaded, after its run started.
  bool cancel_run(std::size_t s) {
    diag::Status status = slots[s].engine->cancel();
    if (!status.ok() && is_fault(status.error())) {
      fault(s, status.error());
      return false;
    }
    return true;  // the run's end (or the halt) ends the job as cancelled
  }

  /// Applies held-back state events in order until one ends the job.
  void replay(std::size_t s, const std::vector<EngineState>& deferred) {
    const std::uint64_t generation = slots[s].generation;
    for (const EngineState state : deferred) {
      if (!slots[s].job || slots[s].generation != generation) {
        return;
      }
      on_state(s, state);
    }
  }

  /// Keeps a state event of a loading job, coalescing a flood: at most
  /// kMaxDeferredStates, then `running` (when one was) and the last state,
  /// or `failed`.
  static void defer(Slot& slot, EngineState state) {
    if (slot.failed_while_loading) {
      return;  // the engine is dead: the fault is applied after `started`
    }
    slot.failed_while_loading = state == EngineState::failed;
    slot.deferred.push_back(state);
    if (slot.deferred.size() <= kMaxDeferredStates) {
      return;
    }
    const auto has = [&slot](EngineState wanted) {
      return std::find(slot.deferred.begin(), slot.deferred.end(), wanted) != slot.deferred.end();
    };
    std::vector<EngineState> kept;
    if (has(EngineState::failed)) {
      kept.push_back(EngineState::failed);
    } else {
      if (has(EngineState::running)) {
        kept.push_back(EngineState::running);
      }
      if (state != EngineState::running) {
        kept.push_back(state);
      }
    }
    slot.deferred = std::move(kept);
  }

  /// A load or run call failed: the states of the load (a fault among
  /// them ends the job as a fault), then the refusal or the fault.
  void start_failed(std::size_t s, std::size_t job, diag::Diagnostic error, const std::vector<EngineState>& deferred) {
    replay(s, deferred);
    if (slots[s].job != job) {
      return;  // a fault event ended it
    }
    if (is_fault(error)) {
      fault(s, std::move(error));
      return;
    }
    JobRecord& rec = records[job];
    if (slots[s].cancel_requested) {
      set_state(rec, JobState::cancelled);
    } else {
      rec.diagnostics.push_back(first_line(std::move(error)));
      append_error_lines(rec, false);
      set_state(rec, JobState::failed);
    }
    slots[s].job.reset();  // the engine refused the deck but is healthy: reused
  }

  std::size_t start_jobs() {
    std::size_t started = 0;
    std::size_t s = 0;
    while (s < slots.size() && !queue.empty()) {
      if (slots[s].job || slots[s].loader) {
        ++s;  // busy, or still starting its pre-started engine (the job waits for it)
        continue;
      }
      const std::size_t job = queue.front();
      queue.pop_front();
      start(s, job);
      ++started;
      if (slots[s].job) {
        ++s;  // otherwise the job ended before it kept the worker: offer the worker again
      }
    }
    return started;
  }

  // --- ending jobs ---

  static void append_error_lines(JobRecord& rec, bool only_errors) {
    for (const std::string& line : rec.errors) {
      if (!only_errors || is_failure_line(line)) {
        rec.diagnostics.push_back(diag::make("SIM-ENGINE-032", line));
      }
    }
  }

  /// D-25 (a): the job fails, the engine is discarded and the worker gets a
  /// new engine for its next job. Without a cause, the engine's own
  /// diagnostic (WorkerEngine keeps the fault) is the cause.
  void fault(std::size_t s, std::optional<diag::Diagnostic> cause) {
    Slot& slot = slots[s];
    if (!cause && slot.engine) {
      if (auto vectors = slot.engine->vectors(); !vectors.ok()) {
        cause = vectors.error();
      }
    }
    if (slot.job) {
      JobRecord& rec = records[*slot.job];
      rec.diagnostics.push_back(diag::make("SIM-ENGINE-030", "simulation engine terminated"));
      if (cause) {
        rec.diagnostics.push_back(first_line(std::move(*cause)));
      }
      append_error_lines(rec, false);
      set_state(rec, JobState::failed);
    }
    slot.engine.reset();
    slot.generation = 0;
    slot.job.reset();
    slot.unused = false;
  }

  void finish(std::size_t s) {
    Slot& slot = slots[s];
    JobRecord& rec = records[*slot.job];
    diag::Outcome<std::vector<Vector>> vectors = slot.engine->take_vectors();  // M9 R10: no copy
    if (!vectors.ok()) {
      fault(s, vectors.error());
      return;
    }
    split_plots(rec, std::move(vectors.value()));
    const std::uint64_t cost = result_cost(rec);
    if (slot.over_budget == 0 && cost > options.result_budget) {
      slot.over_budget = cost;
    }
    if (slot.over_budget != 0) {
      exceed_budget(rec, slot.over_budget);
    } else {
      set_state(rec, outcome(rec, slot.cancel_requested));
    }
    rec.partial = rec.job.state != JobState::completed && !rec.vectors.empty();
    if (rec.job.state == JobState::completed) {
      rec.progress = 1.0;
      // M9 R5; since M9 R10 moved, not copied (result_vectors reads it).
      rec.job.vectors = std::make_shared<const std::vector<Vector>>(std::move(rec.vectors));
      rec.vectors.clear();
    }
    slot.job.reset();  // a healthy engine is reused
    retire_if_worn(slot);
  }

  /// After its jobs_per_engine-th job a healthy engine is replaced: the next
  /// job (or a warm start, when workers are pre-started) starts a new one.
  void retire_if_worn(Slot& slot) const {
    if (options.jobs_per_engine == 0 || ++slot.jobs_run < options.jobs_per_engine) {
      return;
    }
    slot.engine.reset();
    slot.generation = 0;  // late events of the retired engine are dropped
    slot.jobs_run = 0;
  }

  /// "Saved vectors and memory budget": the job fails with its partial result.
  void exceed_budget(JobRecord& rec, std::uint64_t estimate) {
    rec.budget_exceeded = estimate;
    rec.diagnostics.push_back(diag::make("SIM-RESULT-011", "result memory budget exceeded (" +
                                                               std::to_string(estimate) + " > " +
                                                               std::to_string(options.result_budget) + ")"));
    set_state(rec, JobState::failed);
  }

  /// M9 R3: cancels a running job whose streamed values passed the budget;
  /// its run's end fails it (finish). Returns the number of jobs cancelled.
  std::size_t check_budgets() {
    std::size_t cancelled = 0;
    for (std::size_t s = 0; s < slots.size(); ++s) {
      Slot& slot = slots[s];
      if (!slot.job || slot.loader || slot.over_budget != 0 || !slot.streamed || !slot.engine) {
        continue;
      }
      const std::uint64_t values = slot.streamed->load(std::memory_order_relaxed);
      const std::uint64_t estimate = values > UINT64_MAX / 8 ? UINT64_MAX : values * 8;
      if (estimate > options.result_budget) {
        slot.over_budget = estimate;
        (void)cancel_slot(s);  // a fault ends the job at once; the run's end otherwise
        ++cancelled;
      }
    }
    return cancelled;
  }

  /// "Job lifecycle": completed only with a plot and no `Error` line.
  static JobState outcome(JobRecord& rec, bool cancelled) {
    if (cancelled) {
      return JobState::cancelled;
    }
    if (rec.first_error) {
      // The window of 50 lines may have lost the first Error line.
      if (std::find(rec.errors.begin(), rec.errors.end(), *rec.first_error) == rec.errors.end()) {
        rec.diagnostics.push_back(diag::make("SIM-ENGINE-032", *rec.first_error));
      }
      append_error_lines(rec, true);
      return JobState::failed;
    }
    if (rec.vectors.empty()) {
      rec.diagnostics.push_back(diag::make("SIM-ENGINE-037", "the run produced no plot"));
      return JobState::failed;
    }
    return JobState::completed;
  }

  // --- events ---

  void on_output(Slot& slot, std::string line, bool error) {
    JobRecord& rec = records[*slot.job];
    if (error) {
      if (!rec.first_error && is_failure_line(line)) {
        rec.first_error = line;
      }
      rec.errors.push_back(line);
      if (rec.errors.size() > kMaxErrorLines) {
        rec.errors.erase(rec.errors.begin());
      }
    }
    if (rec.log_bytes + line.size() > options.max_log_bytes) {
      ++rec.log_dropped;
      return;
    }
    rec.log_bytes += line.size();
    rec.log.push_back(LogLine{error, std::move(line)});
  }

  void on_dropped(Slot& slot, const EngineEvent& event) {
    JobRecord& rec = records[*slot.job];
    rec.log_dropped += event.dropped;
    if (!rec.first_error && !event.line.empty()) {
      rec.first_error = event.line;
    }
  }

  void on_progress(Slot& slot, const EngineEvent& event) {
    const std::size_t job = *slot.job;
    ProgressTracker& tracker = trackers[job];
    if (event.kind == EngineEvent::Kind::scale) {
      tracker.scale(event.point);
    } else {
      tracker.status(event.line, event.point);
      records[job].status = event.line;
    }
    records[job].progress = tracker.progress();
  }

  void on_state(std::size_t s, EngineState state) {
    Slot& slot = slots[s];
    JobRecord& rec = records[*slot.job];
    switch (state) {
      case EngineState::running:
        slot.saw_running = true;
        slot.halted = false;
        set_state(rec, JobState::running);
        break;
      case EngineState::paused:
        slot.halted = true;
        if (slot.cancel_requested) {
          finish(s);  // the adapter halts a cancelled run as it pauses one
        } else if (rec.job.state == JobState::running) {
          set_state(rec, JobState::paused);
        }
        break;
      case EngineState::idle:
      case EngineState::loaded:
        if (slot.saw_running) {
          finish(s);
        }
        break;
      case EngineState::failed:
        fault(s, std::nullopt);
        break;
    }
  }

  void apply_state(std::size_t s, EngineState state) {
    if (slots[s].loader) {
      defer(slots[s], state);  // the loader owns the engine until `started`
    } else {
      on_state(s, state);
    }
  }

  void apply(EngineEvent event) {
    if (event.slot >= slots.size() || slots[event.slot].generation != event.generation) {
      return;  // an event of a discarded engine
    }
    Slot& slot = slots[event.slot];
    if (!slot.job) {
      apply_idle(event.slot, event);
      return;
    }
    if (slot.failed_while_loading && event.kind != EngineEvent::Kind::started) {
      return;  // a late event of an engine that failed while the job loaded
    }
    switch (event.kind) {
      case EngineEvent::Kind::started: on_started(event.slot); break;
      case EngineEvent::Kind::state: apply_state(event.slot, event.state); break;
      case EngineEvent::Kind::dropped: on_dropped(slot, event); break;
      case EngineEvent::Kind::progress:
      case EngineEvent::Kind::scale: on_progress(slot, event); break;
      default: on_output(slot, std::move(event.line), event.kind == EngineEvent::Kind::error); break;
    }
  }

  /// M9 R11 (VIEWS): moves each running job's streamed points into its
  /// record, before the events that may end it. Returns the jobs updated.
  std::size_t drain_live() {
    std::size_t updated = 0;
    for (Slot& slot : slots) {
      if (slot.job && slot.live && slot.live->drain(records[*slot.job].live)) {
        ++updated;
      }
    }
    return updated;
  }

  std::size_t apply_events() {
    std::vector<EngineEvent> batch = events.take();
    if (options.on_events_taken) {
      options.on_events_taken();
    }
    for (EngineEvent& event : batch) {
      apply(std::move(event));
    }
    return batch.size();
  }

  // --- commands ---

  diag::Outcome<std::size_t> find(const JobId& id) const {
    const auto it = index.find(id);
    if (it == index.end()) {
      return diag::make("SIM-ENGINE-034", "no job " + id);
    }
    return it->second;
  }

  diag::Status command(const JobId& id, JobState required, diag::Status (Engine::*call)()) {
    const auto job = find(id);
    if (!job.ok()) {
      return job.error();
    }
    const auto s = slot_of(job.value());
    if (!s || records[job.value()].job.state != required) {
      return diag::make("SIM-ENGINE-035", "job " + id + " is not " + (required == JobState::paused ? "paused" : "running"));
    }
    diag::Status status = (slots[*s].engine.get()->*call)();
    if (status.ok() && required == JobState::paused) {
      slots[*s].halted = false;  // resumed: a `paused` event follows a new halt only
    }
    if (!status.ok() && is_fault(status.error())) {
      fault(*s, status.error());  // a refusal (the run just ended, say) leaves the job alone
    }
    return status;
  }

  diag::Status cancel_queued(std::size_t job) {
    std::erase(queue, job);
    decks[job] = PreparedDeck{};
    set_state(records[job], JobState::cancelled);
    return diag::Done{};
  }

  diag::Status cancel(const JobId& id) {
    const auto job = find(id);
    if (!job.ok()) {
      return job.error();
    }
    if (records[job.value()].job.state == JobState::queued) {
      return cancel_queued(job.value());
    }
    const auto s = slot_of(job.value());
    if (!s) {
      return diag::make("SIM-ENGINE-035", "job " + id + " is not running");
    }
    return cancel_slot(*s);
  }

  /// Cancels the job of slot `s` in its loader or its engine.
  diag::Status cancel_slot(std::size_t s) {
    Slot& slot = slots[s];
    slot.cancel_requested = true;
    if (slot.loader) {
      slot.loader->cancel = true;  // never waits for the load
      return diag::Done{};
    }
    const bool halted = slot.halted;  // paused: the adapter sends no new event
    diag::Status status = slot.engine->cancel();
    if (!status.ok()) {
      if (is_fault(status.error())) {
        fault(s, status.error());
      } else {
        slot.cancel_requested = false;
      }
      return status;
    }
    if (halted) {
      finish(s);  // the partial vectors are those of the pause
    }
    return status;
  }
};

JobManager::JobManager() : JobManager(JobManagerOptions{}) {}

JobManager::JobManager(JobManagerOptions options) : impl_(std::make_unique<Impl>(std::move(options))) {}

JobManager::~JobManager() = default;
JobManager::JobManager(JobManager&&) noexcept = default;
JobManager& JobManager::operator=(JobManager&&) noexcept = default;

diag::Outcome<JobId> JobManager::submit(PreparedDeck deck, JobOptions options) {
  auto id = impl_->make_id(options);
  if (!id.ok()) {
    return id.error();
  }
  JobRecord rec;
  rec.job.id = id.value();
  rec.job.state = JobState::queued;
  rec.job.names = std::make_shared<const NetNameMap>(std::move(deck.names));
  // M9 R5: the deck's own DUT (a run-set point's deck is a copy of its run
  // set's), unless the caller names one.
  rec.job.dut = !options.dut.empty() ? options.dut : deck.dut;
  if (!rec.job.names->empty()) {
    rec.job.resistors = std::make_shared<const std::vector<ResistorEdge>>(read_resistor_edges(deck.lines, *rec.job.names));
  }
  rec.options = std::move(options);
  const std::size_t n = impl_->records.size();
  impl_->records.push_back(std::move(rec));
  impl_->decks.push_back(std::move(deck));
  impl_->trackers.emplace_back();
  impl_->point_sinks.emplace_back();
  impl_->index.insert_or_assign(id.value(), n);  // a re-run point takes over its id
  impl_->queue.push_back(n);
  return id;
}

std::size_t JobManager::poll_for(std::chrono::milliseconds timeout) {
  impl_->events.wait(timeout);
  return poll();
}

std::size_t JobManager::poll() {
  std::size_t total = 0;
  for (std::size_t pass = 0; pass < kMaxPollPasses; ++pass) {
    const std::size_t n =
        impl_->drain_live() + impl_->apply_events() + impl_->check_budgets() + impl_->start_jobs();
    if (n == 0) {
      break;
    }
    total += n;
  }
  impl_->warm_idle();  // M9 R10: replaces a pre-started engine that faulted or was reset
  return total;
}

diag::Status JobManager::cancel(const JobId& id) {
  return impl_->cancel(id);
}

diag::Status JobManager::pause(const JobId& id) {
  return impl_->command(id, JobState::running, &Engine::pause);
}

diag::Status JobManager::resume(const JobId& id) {
  return impl_->command(id, JobState::paused, &Engine::resume);
}

const JobRecord* JobManager::record(const JobId& id) const {
  const auto it = impl_->index.find(id);
  return it == impl_->index.end() ? nullptr : &impl_->records[it->second];
}

std::optional<JobState> JobManager::state(const JobId& id) const {
  const JobRecord* rec = record(id);
  return rec != nullptr ? std::optional<JobState>{rec->job.state} : std::nullopt;
}

void JobManager::arm_worker_kill(std::optional<std::size_t> point) noexcept {
  impl_->kill_point = point;
}

std::optional<std::size_t> JobManager::armed_worker_kill() const noexcept {
  return impl_->kill_point;
}

std::uint32_t JobManager::workers() const noexcept {
  return impl_->workers;
}

const std::optional<diag::Diagnostic>& JobManager::pool_diagnostic() const noexcept {
  return impl_->pool_diagnostic;
}

std::size_t JobManager::active() const noexcept {
  return impl_->active;
}

std::size_t JobManager::peak_active() const noexcept {
  return impl_->peak;
}

std::uint64_t JobManager::engines_started() const noexcept {
  return impl_->engines;
}

std::size_t JobManager::loading() const noexcept {
  return impl_->loading();
}

std::size_t JobManager::prestart() {
  impl_->prestarting = true;
  impl_->warm_failures = 0;
  return impl_->warm_idle();
}

std::size_t JobManager::warming() const noexcept {
  return impl_->warming();
}

std::size_t JobManager::peak_queued_events() const {
  return impl_->events.peak();
}

const std::optional<diag::Diagnostic>& JobManager::limits_diagnostic() const noexcept {
  return impl_->limits_diagnostic;
}

std::size_t JobManager::max_log_bytes() const noexcept {
  return impl_->options.max_log_bytes;
}

std::uint64_t JobManager::result_budget() const noexcept {
  return impl_->options.result_budget;
}

diag::Status JobManager::set_user_limit(std::optional<std::uint32_t> limit) {
  if (impl_->active != 0 || impl_->loading() != 0) {
    return diag::make("SIM-ENGINE-040", "a job is running; the engine cannot change now");
  }
  PoolInputs pool = impl_->options.pool;
  pool.user_limit = limit;
  auto size = worker_pool_size(pool);
  if (!size.ok()) {
    return size.error();
  }
  impl_->options.pool = pool;
  impl_->pool_diagnostic.reset();
  impl_->workers = size.value();
  // No slot holds a job here (none loads or runs), so dropping the extra
  // slots only destroys idle engines; their late events fail the slot check.
  impl_->settle_warm_starts();
  impl_->slots.resize(size.value());
  impl_->warm_idle();
  return diag::Done{};
}

diag::Status JobManager::reset_engines() {
  if (impl_->active != 0 || impl_->loading() != 0) {
    return diag::make("SIM-ENGINE-040", "a job is running; the engine cannot be reset now");
  }
  // An idle slot's generation is 0, so late events of the destroyed engine
  // (each carries its job's generation) are dropped.
  impl_->settle_warm_starts();
  for (auto& slot : impl_->slots) {
    slot.engine.reset();
    slot.unused = false;
  }
  impl_->warm_idle();  // pre-started workers are replaced by new ones
  return diag::Done{};
}

void JobManager::stream_points(const JobId& id,
                               std::function<void(std::span<const Vector>, std::size_t, double)> sink) {
  const auto it = impl_->index.find(id);
  if (it != impl_->index.end() && impl_->records[it->second].job.state == JobState::queued) {
    impl_->point_sinks[it->second] = std::move(sink);
  }
}

bool JobManager::retain_vectors(const JobId& id, std::vector<Vector> kept) {
  const auto it = impl_->index.find(id);
  if (it == impl_->index.end()) {
    return false;
  }
  JobRecord& rec = impl_->records[it->second];
  const JobState state = rec.job.state;
  if (state != JobState::completed && state != JobState::failed && state != JobState::cancelled) {
    return false;
  }
  rec.earlier_plots = {};
  if (rec.job.vectors != nullptr) {
    // A reader that shares the old vectors keeps its copy until it lets go.
    rec.job.vectors = kept.empty() ? nullptr : std::make_shared<const std::vector<Vector>>(std::move(kept));
    rec.vectors = {};
  } else {
    rec.vectors = std::move(kept);
    rec.vectors.shrink_to_fit();
  }
  return true;
}

std::vector<std::span<const Vector>> result_plots(const JobRecord& rec) {
  std::vector<std::span<const Vector>> plots;
  plots.reserve(rec.earlier_plots.size() + 1);
  for (const std::vector<Vector>& plot : rec.earlier_plots) {
    plots.emplace_back(plot);
  }
  if (const std::vector<Vector>& last = result_vectors(rec); !last.empty()) {
    plots.emplace_back(last);
  }
  return plots;
}

std::vector<JobId> JobManager::ids() const {
  std::vector<JobId> out;
  out.reserve(impl_->records.size());
  for (const JobRecord& rec : impl_->records) {
    out.push_back(rec.job.id);
  }
  return out;
}

}  // namespace hefesto::sim
