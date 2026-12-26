// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: SIMD (task 5.4). See worker_engine.hpp.

#include "sim/engine/worker_engine.hpp"

#include <algorithm>
#include <condition_variable>
#include <deque>
#include <functional>
#include <limits>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "hefesto/platform/worker_host.hpp"

namespace hefesto::sim::worker {

namespace {

using Clock = std::chrono::steady_clock;

// SIM-ENGINE codes of this file (sim/engine/codes.inc).
constexpr std::string_view kNoHost = "SIM-ENGINE-001";
constexpr std::string_view kHandshake = "SIM-ENGINE-002";
constexpr std::string_view kProtocol = "SIM-ENGINE-003";
constexpr std::string_view kMalformed = "SIM-ENGINE-004";
constexpr std::string_view kOversize = "SIM-ENGINE-005";
constexpr std::string_view kUnknownKind = "SIM-ENGINE-006";
constexpr std::string_view kHeartbeat = "SIM-ENGINE-007";
constexpr std::string_view kTerminated = "SIM-ENGINE-008";
constexpr std::string_view kDeckRejected = "SIM-ENGINE-009";
constexpr std::string_view kCommandRejected = "SIM-ENGINE-010";
constexpr std::string_view kBusy = "SIM-ENGINE-011";
constexpr std::string_view kNoVectors = "SIM-ENGINE-012";
constexpr std::string_view kOverBudget = "SIM-ENGINE-013";

constexpr std::string_view kTerminatedText = "simulation engine terminated";
constexpr std::size_t kKeptErrorLines = 50;
constexpr std::size_t kBacklogLines = 1000;
// A streamed vector is grown at most to this many times the points it needs
// now from a transient's progress (reserve_for).
constexpr double kMaxProjection = 8.0;

std::string_view code_of(frames::Error error) {
  switch (error) {
    case frames::Error::oversize: return kOversize;
    case frames::Error::unknown_kind: return kUnknownKind;
    default: return kMalformed;
  }
}

std::string exit_text(const platform::WorkerExit& exit) {
  if (exit.frame_error) {
    return "the worker sent a bad frame (" + exit.detail + ")";
  }
  return exit.exited() ? "the worker exited with status " + std::to_string(exit.status)
                       : "the worker was killed by signal " + std::to_string(exit.signal);
}

// Protocol 3 (M9 R13): a run's vectors are told apart by plot and name
// (`v(out)` of `op1` and of `tran1`).
std::string vector_key(const frames::VecChunk& chunk) {
  std::string key = chunk.plot;
  key += '\0';
  key += chunk.name;
  return key;
}

// What a vector of `length` points costs against the result budget: its
// values and a fixed overhead per vector (so empty vectors count too).
std::uint64_t result_bytes(const frames::VecChunk& chunk) {
  constexpr std::uint64_t kPerVector = 64;
  const std::uint64_t per_point = chunk.complex ? 2 * sizeof(double) : sizeof(double);
  const std::uint64_t cap = std::numeric_limits<std::uint64_t>::max() / per_point;
  return kPerVector + chunk.name.size() + chunk.type.size() + chunk.plot.size() + std::min(chunk.length, cap) * per_point;
}

class WorkerEngine final : public Engine {
 public:
  WorkerEngine(std::unique_ptr<platform::WorkerChannel> channel, const Limits& limits)
      : channel_(std::move(channel)), worker_(channel_.get()), limits_(limits) {
    channel_->on_frame([this](std::span<const std::byte> frame) { handle_frame(frame); });
    channel_->on_exit([this](const platform::WorkerExit& exit) { handle_exit(exit); });
  }

  WorkerEngine(const WorkerEngine&) = delete;
  WorkerEngine& operator=(const WorkerEngine&) = delete;

  ~WorkerEngine() override {
    begin_close();
    if (watchdog_.joinable()) {
      watchdog_.join();
    }
    channel_.reset();  // ends the worker and joins the reader thread while the members live
  }

  // Marks the engine closing and kills its worker, whose exit (the kernel
  // freeing its memory) then overlaps whatever the caller does before the
  // destructor joins the reader.
  void begin_close() override {
    {
      std::lock_guard lock{mutex_};
      closing_ = true;
    }
    changed_.notify_all();
    worker_->terminate();
  }

  // Waits for the hello frame and checks the protocol version.
  diag::Status handshake() {
    std::unique_lock lock{mutex_};
    const bool done = changed_.wait_for(lock, limits_.handshake, [this] { return hello_ || fault_; });
    if (fault_) {
      return *fault_;
    }
    if (!done) {
      lock.unlock();
      return fail(kHandshake, "no version handshake within " + std::to_string(limits_.handshake.count()) + " ms");
    }
    if (hello_->protocol != frames::kProtocolVersion) {
      const std::uint32_t protocol = hello_->protocol;
      lock.unlock();
      return fail(kProtocol, "the worker speaks protocol " + std::to_string(protocol) + ", expected " +
                                 std::to_string(frames::kProtocolVersion));
    }
    last_beat_ = Clock::now();
    lock.unlock();
    watchdog_ = std::thread([this] { watch(); });
    return diag::Done{};
  }

  // The job-log lines that came before any on_output (the hello's
  // confinement notes) are delivered to the first one, before any later
  // line: the reader waits on delivery_mutex_ meanwhile.
  void set_callbacks(EngineCallbacks callbacks) override {
    std::lock_guard delivery{delivery_mutex_};
    std::vector<frames::Output> backlog;
    EngineCallbacks sink;
    {
      std::lock_guard lock{mutex_};
      callbacks_ = std::move(callbacks);
      if (callbacks_.on_output) {
        backlog.swap(backlog_);
        sink = callbacks_;
      }
    }
    for (const frames::Output& line : backlog) {
      deliver(sink, line);
    }
  }

  // Error-stream lines go to on_error when it is set, else to on_output.
  static void deliver(const EngineCallbacks& c, const frames::Output& output) {
    if (output.stream == frames::Stream::error && c.on_error) {
      c.on_error(output.text);
    } else if (c.on_output) {
      c.on_output(output.text);
    }
  }

  diag::Status load(const std::vector<std::string>& deck, const LoadOptions& options) override {
    std::lock_guard request_lock{request_mutex_};
    if (job_loaded_) {
      if (diag::Status reset = command(frames::Command::reset); !reset) {
        return reset;
      }
    }
    {
      std::lock_guard lock{mutex_};
      results_.clear();
      results_ready_ = false;
    }
    job_loaded_ = true;
    for (const frames::Load& chunk : frames::load_chunks(deck, options.seed, options.init_commands)) {
      if (diag::Status sent = send(chunk); !sent) {
        return sent;
      }
    }
    return await_reply(frames::kRequestLoad);
  }

  diag::Status run() override {
    std::lock_guard request_lock{request_mutex_};
    {
      std::lock_guard lock{mutex_};
      results_ready_ = false;
    }
    return command(frames::Command::run);
  }
  diag::Status pause() override { return locked_command(frames::Command::pause); }
  diag::Status resume() override { return locked_command(frames::Command::resume); }
  diag::Status cancel() override { return locked_command(frames::Command::cancel); }

  // M9 R15 (row R15-SIM-2): SIGKILL, then the exit the reader thread reports
  // (handle_exit records the fault, "the worker was killed by signal 9").
  diag::Status kill_worker() override {
    worker_->terminate();
    std::unique_lock lock{mutex_};
    changed_.wait_for(lock, limits_.handshake, [this] { return fault_.has_value() || closing_; });
    if (fault_) {
      return *fault_;
    }
    return diag::make(kTerminated, std::string{kTerminatedText} + ": the worker was killed");
  }

  diag::Outcome<std::vector<Vector>> vectors() const override {
    std::lock_guard lock{mutex_};
    if (fault_) {
      return *fault_;
    }
    if (!results_ready_) {
      return diag::make(kNoVectors, "no result vectors: no run has ended");
    }
    return results_;
  }

  diag::Outcome<std::vector<Vector>> take_vectors() override {
    std::lock_guard lock{mutex_};
    if (fault_) {
      return *fault_;
    }
    if (!results_ready_) {
      return diag::make(kNoVectors, "no result vectors: no run has ended");
    }
    return std::exchange(results_, {});
  }

 private:
  // --- requests (caller threads, one at a time) --------------------------------------

  diag::Status locked_command(frames::Command which) {
    std::lock_guard request_lock{request_mutex_};
    return command(which);
  }

  diag::Status command(frames::Command which) {
    if (diag::Status sent = send(frames::Cmd{which}); !sent) {
      return sent;
    }
    return await_reply(static_cast<std::uint8_t>(which));
  }

  // Sends without holding mutex_: the worker may be blocked writing to us.
  diag::Status send(const frames::Message& message) {
    {
      std::lock_guard lock{mutex_};
      if (fault_) {
        return *fault_;
      }
    }
    const std::vector<std::byte> body = frames::encode(message);
    if (diag::Status sent = worker_->send(body); !sent) {
      return fail(kTerminated, std::string{kTerminatedText} + ": " + sent.error().text);
    }
    return diag::Done{};
  }

  diag::Status await_reply(std::uint8_t request) {
    std::unique_lock lock{mutex_};
    changed_.wait(lock, [this] { return !replies_.empty() || fault_ || closing_; });
    if (fault_) {
      return *fault_;
    }
    if (replies_.empty()) {
      return diag::make(kTerminated, std::string{kTerminatedText} + ": the engine is closing");
    }
    frames::Reply reply = std::move(replies_.front());
    replies_.pop_front();
    lock.unlock();
    if (reply.request != request) {
      return fail(kMalformed, "reply to request " + std::to_string(reply.request) + ", expected " +
                                  std::to_string(request));
    }
    if (reply.ok) {
      return diag::Done{};
    }
    if (reply.message == "engine busy") {
      return diag::make(kBusy, "engine busy");
    }
    return diag::make(request == frames::kRequestLoad ? kDeckRejected : kCommandRejected, reply.message);
  }

  // --- faults ---------------------------------------------------------------------------

  // Records the first fault, terminates the worker and reports `failed`.
  // Returns the fault's diagnostic (the first one when several race).
  diag::Diagnostic fail(std::string_view code, std::string text) {
    EngineCallbacks report;
    diag::Diagnostic fault;
    bool closing = false;
    {
      std::lock_guard lock{mutex_};
      closing = closing_;
      if (!fault_) {
        if (!text.starts_with(kTerminatedText)) {
          text = std::string{kTerminatedText} + ": " + text;
        }
        for (const std::string& line : error_lines_) {
          text += "\n" + line;
        }
        fault_ = diag::make(code, std::move(text));
        report = closing_ ? EngineCallbacks{} : callbacks_;
      }
      fault = *fault_;
    }
    changed_.notify_all();
    if (!closing) {
      worker_->terminate();  // while closing, the destructor ends the worker
    }
    if (report.on_state) {
      report.on_state(EngineState::failed);
    }
    return fault;
  }

  void watch() {
    std::unique_lock lock{mutex_};
    while (!closing_ && !fault_) {
      changed_.wait_for(lock, limits_.watchdog_period);
      if (!closing_ && !fault_ && Clock::now() - last_beat_ > limits_.heartbeat_timeout) {
        lock.unlock();
        fail(kHeartbeat, "no heartbeat for " + std::to_string(limits_.heartbeat_timeout.count()) + " ms");
        lock.lock();
      }
    }
  }

  // --- the reader thread -------------------------------------------------------------------

  void handle_exit(const platform::WorkerExit& exit) {
    if (exit.frame_error) {
      fail(exit.detail.starts_with("oversize") ? kOversize : kMalformed, exit_text(exit));
      return;
    }
    fail(kTerminated, exit_text(exit));
  }

  void handle_frame(std::span<const std::byte> body) {
    frames::Decoded decoded = frames::decode(body, limits_.max_frame_bytes);
    if (decoded.error != frames::Error::none) {
      fail(code_of(decoded.error), "the worker sent a bad frame (" + std::string{frames::error_name(decoded.error)} +
                                       ": " + decoded.detail + ")");
      return;
    }
    std::visit([this](auto& message) { handle(message); }, *decoded.message);
  }

  EngineCallbacks callbacks() {
    std::lock_guard lock{mutex_};
    return closing_ ? EngineCallbacks{} : callbacks_;
  }

  void handle(frames::Hello& hello) {
    {
      std::lock_guard lock{mutex_};
      if (!hello_) {
        hello_ = std::move(hello);
        changed_.notify_all();
        return;
      }
    }
    fail(kMalformed, "the worker sent a second hello");
  }

  void handle(frames::Output& output) {
    std::lock_guard delivery{delivery_mutex_};
    {
      std::lock_guard lock{mutex_};
      if (output.stream == frames::Stream::error) {
        error_lines_.push_back(output.text);
        if (error_lines_.size() > kKeptErrorLines) {
          error_lines_.pop_front();
        }
      }
      if (!callbacks_.on_output) {
        if (backlog_.size() < kBacklogLines) {
          backlog_.push_back(output);
        }
        return;
      }
    }
    deliver(callbacks(), output);
  }

  void handle(frames::Progress& progress) {
    if (progress.status == "tran") {
      std::lock_guard lock{mutex_};
      transient_percent_ = progress.point;
    }
    if (const EngineCallbacks c = callbacks(); c.on_progress) {
      c.on_progress(progress.status, progress.point);
    }
  }

  void handle(frames::Data& data) {
    if (const EngineCallbacks c = callbacks(); c.on_data) {
      for (const frames::DataValue& value : data.values) {
        c.on_data(value.name, value.value);
      }
    }
  }

  void handle(frames::StateChange& change) {
    if (change.state == frames::State::failed) {
      fail(kTerminated, "the engine faulted");
      return;
    }
    std::lock_guard delivery{delivery_mutex_};  // after the backlog's lines
    if (const EngineCallbacks c = callbacks(); c.on_state) {
      c.on_state(static_cast<EngineState>(change.state));
    }
  }

  void handle(frames::Reply& reply) {
    {
      std::lock_guard lock{mutex_};
      replies_.push_back(std::move(reply));
    }
    changed_.notify_all();
  }

  // Protocol 2 (Q-SIM-33): a chunk at offset 0 starts a vector, a later one
  // continues the vector of its name where it stopped; the chunks of a run
  // may come while it runs, a round of every vector at each progress report.
  void handle(frames::VecChunk& chunk) {
    std::unique_lock lock{mutex_};
    const bool fresh = chunk.offset == 0 && partial_.empty();
    const bool within = chunk.offset == 0 ? start_vector(chunk) : continue_vector(chunk);
    if (!within) {
      const std::uint64_t budget = limits_.max_result_bytes;
      lock.unlock();
      fail(kOverBudget, "the worker sent more result data than the budget of " + std::to_string(budget) + " bytes");
      return;
    }
    // A later chunk of the last vector ends a round of the run's vectors.
    const bool round_end = chunk.offset > 0 && !bad_chunk_ && continued_ + 1 == partial_.size();
    const double fraction = transient_percent_ > 0.0 ? transient_percent_ / 100.0 : 0.0;
    std::function<void(std::span<const Vector>, std::size_t, double)> report;
    // A final send of several plots (protocol 3) is no round of one run.
    if ((fresh || round_end) && !closing_ && !mixed_plots_) {
      report = callbacks_.on_points;  // copied a round at a time, not per chunk
    }
    lock.unlock();
    if (fresh) {
      reported_points_ = 0;
    }
    if (report) {
      report_points(report, fresh, round_end, fraction);
    }
  }

  // Q-SIM-40, on the reader thread (the only one that changes partial_):
  // a new set of vectors voids what was reported; after a chunk that
  // continued the last vector (the end of a round), the points every
  // vector now holds. The first round is reported with the second.
  void report_points(const std::function<void(std::span<const Vector>, std::size_t, double)>& report, bool fresh,
                     bool round_end, double fraction) {
    if (fresh) {
      report(partial_, 0, fraction);
    }
    if (!round_end) {
      return;
    }
    std::size_t points = partial_.front().real.size();
    for (const Vector& v : partial_) {
      points = std::min(points, v.real.size());
    }
    if (points > reported_points_) {
      reported_points_ = points;
      report(partial_, points, fraction);
    }
  }

  // Under mutex_: counts `cost` against the result budget; false past it.
  bool charge(std::uint64_t cost) {
    if (cost > limits_.max_result_bytes - std::min(partial_bytes_, limits_.max_result_bytes)) {
      return false;
    }
    partial_bytes_ += cost;
    return true;
  }

  // Under mutex_: a new vector from its first chunk (taken, not copied).
  // False past the result budget.
  bool start_vector(frames::VecChunk& chunk) {
    if (!charge(result_bytes(chunk))) {
      return false;
    }
    if (!partial_index_.try_emplace(vector_key(chunk), partial_.size()).second) {
      bad_chunk_ = true;  // a second vector of that plot and name
      return true;
    }
    Vector& v = partial_.emplace_back();
    v.name = std::move(chunk.name);
    v.type = std::move(chunk.type);
    v.complex = chunk.complex;
    v.real = std::move(chunk.real);
    v.imag = std::move(chunk.imag);
    v.plot = std::move(chunk.plot);
    mixed_plots_ = mixed_plots_ || v.plot != partial_.front().plot;
    partial_length_.push_back(chunk.length);
    return true;
  }

  // Under mutex_: the next values of a started vector; a length beyond the
  // one counted so far is counted against the budget (a vector sent while
  // its run lasts grows). False past the result budget.
  bool continue_vector(const frames::VecChunk& chunk) {
    const auto it = partial_index_.find(vector_key(chunk));
    if (it == partial_index_.end() || partial_[it->second].real.size() != chunk.offset ||
        partial_[it->second].complex != chunk.complex) {
      bad_chunk_ = true;
      return true;
    }
    continued_ = it->second;
    Vector& v = partial_[it->second];
    std::uint64_t& length = partial_length_[it->second];
    const std::uint64_t per_point = chunk.complex ? 2 * sizeof(double) : sizeof(double);
    const std::uint64_t growth = std::min(chunk.length - std::min(chunk.length, length),
                                          std::numeric_limits<std::uint64_t>::max() / per_point);
    if (!charge(growth * per_point)) {
      return false;
    }
    reserve_for(v, chunk);
    v.real.insert(v.real.end(), chunk.real.begin(), chunk.real.end());
    v.imag.insert(v.imag.end(), chunk.imag.begin(), chunk.imag.end());
    length = std::max(length, chunk.length);
    return true;
  }

  // Under mutex_: room for `chunk` after what `vector` holds. A transient's
  // vector is grown once to the length its last progress report projects
  // (points so far / fraction of the run done, with a sixteenth to spare, at
  // most kMaxProjection times its length), not doubled again and again: each
  // doubling copied the whole vector and faulted in fresh pages, and the copy
  // the run's last points caused fell on the job's serial tail (rc1000
  // overhead, Q-SIM-39). Without a report it grows as std::vector does.
  void reserve_for(Vector& vector, const frames::VecChunk& chunk) const {
    const std::size_t needed = vector.real.size() + chunk.real.size();
    if (needed <= vector.real.capacity()) {
      return;
    }
    std::size_t target = std::max(needed, 2 * vector.real.capacity());
    if (transient_percent_ > 0.0 && transient_percent_ < 100.0) {
      const double projected = static_cast<double>(chunk.length) * (100.0 / transient_percent_) * (17.0 / 16.0);
      const double bound = static_cast<double>(needed) * kMaxProjection;
      target = std::max(needed, static_cast<std::size_t>(std::min(projected, bound)));
    }
    vector.real.reserve(target);
    if (vector.complex) {
      vector.imag.reserve(target);
    }
  }

  void handle(frames::VectorsReset& /*reset*/) {
    {
      std::lock_guard lock{mutex_};
      clear_partial();
    }
    // M9 R11 (VIEWS): the job manager voids the job's live points too.
    if (const EngineCallbacks c = callbacks(); c.on_vectors_reset) {
      c.on_vectors_reset();
    }
  }

  // Under mutex_.
  void clear_partial() {
    partial_.clear();
    partial_length_.clear();
    partial_index_.clear();
    partial_bytes_ = 0;
    bad_chunk_ = false;
    mixed_plots_ = false;
  }

  void handle(frames::VectorsDone& done) {
    bool consistent = false;
    {
      std::lock_guard lock{mutex_};
      transient_percent_ = -1.0;  // the run ended; the next one reports afresh
      consistent = !bad_chunk_ && partial_.size() == done.count;
      for (std::size_t i = 0; consistent && i < partial_.size(); ++i) {
        consistent = partial_[i].real.size() == partial_length_[i];
      }
      if (consistent) {
        results_ = std::exchange(partial_, {});
        results_ready_ = true;
      }
      clear_partial();
    }
    if (!consistent) {
      fail(kMalformed, "the worker sent an inconsistent set of vectors");
    }
  }

  void handle(frames::Beat& /*beat*/) {
    std::lock_guard lock{mutex_};
    last_beat_ = Clock::now();
  }

  void handle(frames::Load& /*load*/) { fail(kMalformed, "the worker sent a load frame"); }
  void handle(frames::Cmd& /*cmd*/) { fail(kMalformed, "the worker sent a cmd frame"); }

  std::unique_ptr<platform::WorkerChannel> channel_;
  platform::WorkerChannel* worker_;  // channel_.get(), stable while channel_ is reset
  Limits limits_;
  std::thread watchdog_;
  std::mutex request_mutex_;  // one request at a time
  std::mutex delivery_mutex_;  // orders the backlog before later callbacks
  bool job_loaded_ = false;   // under request_mutex_

  mutable std::mutex mutex_;  // everything below
  std::condition_variable changed_;
  EngineCallbacks callbacks_;
  std::optional<frames::Hello> hello_;
  std::optional<diag::Diagnostic> fault_;
  bool closing_ = false;
  Clock::time_point last_beat_ = Clock::now();
  std::deque<frames::Reply> replies_;
  std::deque<std::string> error_lines_;
  std::vector<frames::Output> backlog_;  // output before the first on_output
  // The vectors being assembled from their chunks, and the length each
  // one's chunks announce. Only the reader thread changes them (Q-SIM-40:
  // on_points reads partial_ without mutex_).
  std::vector<Vector> partial_;
  std::vector<std::uint64_t> partial_length_;
  std::size_t continued_ = 0;        // the vector of the last chunk that continued one
  std::size_t reported_points_ = 0;  // reader thread only: the last on_points count
  std::unordered_map<std::string, std::size_t> partial_index_;
  std::uint64_t partial_bytes_ = 0;  // result_bytes of partial_
  bool bad_chunk_ = false;
  bool mixed_plots_ = false;  // partial_ holds vectors of more than one plot
  double transient_percent_ = -1.0;  // the running transient's last progress report, -1 for none
  std::vector<Vector> results_;
  bool results_ready_ = false;
};

}  // namespace

Limits clamped(const Limits& limits) {
  const Limits defaults;
  Limits out;
  out.max_frame_bytes = std::clamp(limits.max_frame_bytes, 1U, defaults.max_frame_bytes);
  const std::chrono::milliseconds one{1};
  out.handshake = std::clamp(limits.handshake, one, defaults.handshake);
  out.heartbeat_timeout = std::clamp(limits.heartbeat_timeout, one, defaults.heartbeat_timeout);
  out.watchdog_period = std::clamp(limits.watchdog_period, one, defaults.watchdog_period);
  out.max_result_bytes = std::clamp(limits.max_result_bytes, std::uint64_t{1}, defaults.max_result_bytes);
  return out;
}

diag::Outcome<std::unique_ptr<Engine>> make(platform::WorkerHost* host, const WorkerEngineOptions& options,
                                            const Limits& limits, const std::vector<std::string>& args) {
  if (host == nullptr) {
    return diag::make(kNoHost, "no worker host: simulation is unavailable");
  }
  const Limits bounded = clamped(limits);
  platform::WorkerSpec spec;
  spec.program = options.program;
  spec.args = args;
  if (!options.live_data) {
    spec.args.emplace_back("--no-live-data");
  }
  spec.env = {{"GLIBC_TUNABLES", std::string{kWorkerMallocTunables}}};
  spec.job_dir = options.job_dir;
  spec.readonly_roots = options.readonly_roots;
  spec.max_frame_bytes = bounded.max_frame_bytes;
  auto channel = host->start(spec);
  if (!channel) {
    return channel.error();
  }
  auto engine = std::make_unique<WorkerEngine>(std::move(channel).value(), bounded);
  if (diag::Status ready = engine->handshake(); !ready) {
    return ready.error();
  }
  return std::unique_ptr<Engine>{std::move(engine)};
}

}  // namespace hefesto::sim::worker
