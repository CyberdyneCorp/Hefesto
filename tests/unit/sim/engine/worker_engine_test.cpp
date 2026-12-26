// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// WorkerEngine over an in-memory WorkerHost (openspec/changes/
// m9-lvs-simulation design D9; capability simulation-engine-embedding
// "Crash containment on desktop", "Worker channel limits", "Single engine
// instance per address space", "Deterministic engine initialisation").
// The fake channel plays the worker: it answers each request from a script
// and can send any frame, so every fault path is reachable without a
// process. tests/unit/platform/worker_host_simd_test.cpp runs the real
// hefesto-simd.
//
// Owner: SIMD.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cstdint>
#include <deque>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "hefesto/platform/worker_host.hpp"
#include "hefesto/sim/engine/engine.hpp"
#include "hefesto/sim/engine/frames.hpp"
// The private header of sim/engine (worker::make with lowered limits).
#include "../../../../src/core/src/sim/engine/worker_engine.hpp"

namespace frames = hefesto::sim::frames;
namespace platform = hefesto::platform;
namespace sim = hefesto::sim;
using namespace std::chrono_literals;

namespace {

class FakeChannel;
using Script = std::function<void(const frames::Message& received, FakeChannel& worker)>;

class FakeChannel final : public platform::WorkerChannel {
 public:
  FakeChannel(Script script, std::shared_ptr<std::atomic<bool>> terminated)
      : script_(std::move(script)), terminated_flag_(std::move(terminated)) {}

  hefesto::diag::Status send(std::span<const std::byte> frame) override {
    if (closed_) {
      return hefesto::diag::make("PLATFORM-WORKER-002", "closed");
    }
    const frames::Decoded decoded = frames::decode(frame);
    REQUIRE(decoded.error == frames::Error::none);
    {
      std::lock_guard lock{mutex_};
      received_.push_back(*decoded.message);
    }
    if (script_) {
      script_(*decoded.message, *this);
    }
    return hefesto::diag::Done{};
  }
  void on_frame(FrameHandler handler) override {
    std::deque<std::vector<std::byte>> pending;
    {
      std::lock_guard lock{mutex_};
      frame_handler_ = std::move(handler);
      pending.swap(pending_);
    }
    for (const auto& frame : pending) {
      frame_handler_(frame);
    }
  }
  void on_exit(ExitHandler handler) override { exit_handler_ = std::move(handler); }
  void terminate() override {
    terminated_ = true;
    *terminated_flag_ = true;
    closed_ = true;
  }
  [[nodiscard]] std::int64_t process_id() const noexcept override { return 1; }

  // The worker's side.
  void emit(const frames::Message& message) { emit_raw(frames::encode(message)); }
  void emit_raw(std::vector<std::byte> body) {
    {
      std::lock_guard lock{mutex_};
      if (!frame_handler_) {
        pending_.push_back(std::move(body));
        return;
      }
    }
    frame_handler_(body);
  }
  void exit(platform::WorkerExit status) {
    closed_ = true;
    if (exit_handler_) {
      exit_handler_(status);
    }
  }

  std::vector<frames::Message> received() {
    std::lock_guard lock{mutex_};
    return received_;
  }
  std::atomic<bool> terminated_{false};

 private:
  Script script_;
  std::shared_ptr<std::atomic<bool>> terminated_flag_;  // outlives the channel
  std::mutex mutex_;
  FrameHandler frame_handler_;
  ExitHandler exit_handler_;
  std::deque<std::vector<std::byte>> pending_;
  std::vector<frames::Message> received_;
  std::atomic<bool> closed_{false};
};

class FakeHost final : public platform::WorkerHost {
 public:
  FakeHost(Script script, bool hello = true, std::uint32_t protocol = frames::kProtocolVersion)
      : script_(std::move(script)), hello_(hello), protocol_(protocol) {}

  [[nodiscard]] bool supported() const noexcept override { return true; }
  hefesto::diag::Outcome<std::unique_ptr<platform::WorkerChannel>> start(const platform::WorkerSpec& spec) override {
    spec_ = spec;
    auto channel = std::make_unique<FakeChannel>(script_, terminated);
    channel_ = channel.get();
    if (hello_) {
      channel->emit(frames::Hello{protocol_, "fake 1"});
    }
    return std::unique_ptr<platform::WorkerChannel>{std::move(channel)};
  }

  FakeChannel* channel_ = nullptr;  // dangles once the engine is gone
  // Set by terminate(); readable after a failed make() destroyed the channel.
  std::shared_ptr<std::atomic<bool>> terminated = std::make_shared<std::atomic<bool>>(false);
  platform::WorkerSpec spec_;

 private:
  Script script_;
  bool hello_;
  std::uint32_t protocol_;
};

// Replies ok to every request; a run sends two vectors and `loaded`.
void healthy(const frames::Message& message, FakeChannel& worker) {
  if (const auto* load = std::get_if<frames::Load>(&message)) {
    if ((load->flags & frames::kLoadLast) != 0) {
      worker.emit(frames::Reply{frames::kRequestLoad, true, ""});
    }
    return;
  }
  const auto& cmd = std::get<frames::Cmd>(message);
  worker.emit(frames::Reply{static_cast<std::uint8_t>(cmd.command), true, ""});
  if (cmd.command == frames::Command::run) {
    worker.emit(frames::StateChange{frames::State::running});
    worker.emit(frames::VecChunk{"time", "time", false, 3, 0, {0.0, 1.0}, {}});
    worker.emit(frames::VecChunk{"time", "time", false, 3, 2, {2.0}, {}});
    worker.emit(frames::VecChunk{"v(out)", "voltage", true, 1, 0, {0.5}, {0.25}});
    worker.emit(frames::VectorsDone{2});
    worker.emit(frames::StateChange{frames::State::loaded});
  }
}

struct Recorder {
  std::mutex mutex;
  std::vector<sim::EngineState> states;
  std::vector<std::string> output;

  sim::EngineCallbacks callbacks() {
    sim::EngineCallbacks c;
    c.on_state = [this](sim::EngineState s) {
      std::lock_guard lock{mutex};
      states.push_back(s);
    };
    c.on_output = [this](std::string_view line) {
      std::lock_guard lock{mutex};
      output.emplace_back(line);
    };
    return c;
  }
  bool saw(sim::EngineState s) {
    std::lock_guard lock{mutex};
    return std::find(states.begin(), states.end(), s) != states.end();
  }
};

sim::worker::Limits fast_limits() {
  sim::worker::Limits limits;
  limits.handshake = 300ms;
  limits.heartbeat_timeout = 300ms;
  limits.watchdog_period = 10ms;
  return limits;
}

std::unique_ptr<sim::Engine> start(FakeHost& host, const sim::worker::Limits& limits = {}) {
  sim::WorkerEngineOptions options;
  options.job_dir = "/jobs/1";
  options.readonly_roots = {"/pdks"};
  auto engine = sim::worker::make(&host, options, limits);
  REQUIRE(engine.ok());
  return std::move(engine).value();
}

}  // namespace

TEST_CASE("the worker spec carries the program, job directory and read-only roots",
          "[cap:simulation-engine-embedding][req:Worker confinement]") {
  FakeHost host{healthy};
  const auto engine = start(host);
  CHECK(host.spec_.program == "hefesto-simd");
  CHECK(host.spec_.job_dir == "/jobs/1");
  CHECK(host.spec_.readonly_roots == std::vector<std::string>{"/pdks"});
  CHECK(host.spec_.max_frame_bytes == frames::kMaxFrameBytes);
  CHECK(host.spec_.env.size() == 1);  // only the malloc tunables (below)
}

// M9 R10 (sim-bench): without a live viewer the worker is started with
// --no-live-data, so its engine registers no per-point data callback.
TEST_CASE("the worker spec asks for no live data when live_data is off",
          "[cap:simulation-engine-embedding][req:Callback contract]") {
  FakeHost live{healthy};
  const auto with = start(live);
  CHECK(live.spec_.args.empty());
  FakeHost quiet{healthy};
  sim::WorkerEngineOptions options;
  options.live_data = false;
  const auto without = sim::worker::make(&quiet, options, {}, {"--heartbeat-ms=100"});
  REQUIRE(without.ok());
  CHECK(quiet.spec_.args == std::vector<std::string>{"--heartbeat-ms=100", "--no-live-data"});
}

// M9 R10 (sim-bench, PR #190): the worker's environment is exactly the
// malloc tunables that put ngspice's vectors on huge pages under glibc;
// nothing of the user's environment.
TEST_CASE("the worker spec's only environment is the malloc tunables",
          "[cap:simulation-engine-embedding][req:Crash containment on desktop]") {
  FakeHost host{healthy};
  const auto engine = start(host);
  REQUIRE(engine != nullptr);
  using Env = std::vector<std::pair<std::string, std::string>>;
  CHECK(host.spec_.env == Env{{"GLIBC_TUNABLES", std::string{sim::kWorkerMallocTunables}}});
  CHECK(sim::kWorkerMallocTunables.find("glibc.malloc.hugetlb=1") != std::string_view::npos);
  CHECK(sim::kWorkerMallocTunables.find("glibc.malloc.arena_max=1") != std::string_view::npos);
}

TEST_CASE("an unsupported host makes the engine unavailable with the platform diagnostic",
          "[cap:hefesto-architecture][req:Long-lived worker processes]") {
  platform::UnsupportedWorkerHost host;
  CHECK_FALSE(host.supported());
  const auto engine = sim::make_worker_engine(&host, {});
  REQUIRE_FALSE(engine.ok());
  CHECK(engine.error().code == "PLATFORM-UNSUPPORTED-001");
}

TEST_CASE("load, run and vectors go through the worker",
          "[cap:simulation-engine-embedding][req:Crash containment on desktop]") {
  FakeHost host{healthy};
  const auto engine = start(host);
  Recorder recorder;
  engine->set_callbacks(recorder.callbacks());
  CHECK_FALSE(engine->vectors().ok());
  CHECK(engine->vectors().error().code == "SIM-ENGINE-012");
  REQUIRE(engine->load({"* rc", "R1 a 0 1k"}).ok());
  REQUIRE(engine->run().ok());
  const auto vectors = engine->vectors();
  REQUIRE(vectors.ok());
  REQUIRE(vectors.value().size() == 2);
  CHECK(vectors.value()[0].name == "time");
  CHECK(vectors.value()[0].real == std::vector<double>{0.0, 1.0, 2.0});
  CHECK(vectors.value()[1].complex);
  CHECK(vectors.value()[1].imag == std::vector<double>{0.25});
  CHECK(recorder.saw(sim::EngineState::running));
  CHECK(recorder.saw(sim::EngineState::loaded));
}

// M9 R10 (sim-bench overhead): the job manager takes the final vectors
// instead of copying them out of the engine.
TEST_CASE("take_vectors hands the result over and keeps no copy",
          "[cap:simulation-analyses-and-results][req:Final vector retrieval]") {
  FakeHost host{healthy};
  const auto engine = start(host);
  Recorder recorder;
  engine->set_callbacks(recorder.callbacks());
  CHECK(engine->take_vectors().error().code == "SIM-ENGINE-012");
  REQUIRE(engine->load({"* rc", "R1 a 0 1k"}).ok());
  REQUIRE(engine->run().ok());
  const auto taken = engine->take_vectors();
  REQUIRE(taken.ok());
  REQUIRE(taken.value().size() == 2);
  CHECK(taken.value()[0].real == std::vector<double>{0.0, 1.0, 2.0});
  const auto after = engine->vectors();
  REQUIRE(after.ok());
  CHECK(after.value().empty());
}

TEST_CASE("a reused worker clears the last job and reseeds before the next load",
          "[cap:simulation-engine-embedding][req:Single engine instance per address space]") {
  FakeHost host{healthy};
  const auto engine = start(host);
  REQUIRE(engine->load({"* job 1"}).ok());
  REQUIRE(engine->run().ok());
  REQUIRE(engine->load({"* job 2"}).ok());
  const std::vector<frames::Message> received = host.channel_->received();
  REQUIRE(received.size() == 4);
  CHECK(std::get<frames::Load>(received[0]).seed == 1);
  CHECK(std::get<frames::Cmd>(received[1]).command == frames::Command::run);
  CHECK(std::get<frames::Cmd>(received[2]).command == frames::Command::reset);
  CHECK(std::get<frames::Load>(received[3]).seed == 1);
  CHECK(std::get<frames::Load>(received[3]).lines == std::vector<std::string>{"* job 2"});
}

TEST_CASE("rejections and engine busy are reported with their codes",
          "[cap:simulation-engine-embedding][req:Engine threading model]") {
  FakeHost host{[](const frames::Message& message, FakeChannel& worker) {
    if (std::holds_alternative<frames::Load>(message)) {
      worker.emit(frames::Reply{frames::kRequestLoad, false, "Error: unknown subckt: xinv"});
    } else {
      const auto command = static_cast<std::uint8_t>(std::get<frames::Cmd>(message).command);
      worker.emit(frames::Reply{command, false, command == 1 ? "engine busy" : "no analysis is running"});
    }
  }};
  const auto engine = start(host);
  const auto load = engine->load({"x1 a b xinv"});
  REQUIRE_FALSE(load.ok());
  CHECK(load.error().code == "SIM-ENGINE-009");
  CHECK(load.error().text == "Error: unknown subckt: xinv");
  CHECK(engine->run().error().code == "SIM-ENGINE-011");
  CHECK(engine->pause().error().code == "SIM-ENGINE-010");
}

TEST_CASE("the handshake must arrive in time and speak this protocol",
          "[cap:simulation-engine-embedding][req:Worker channel limits]") {
  SECTION("no hello") {
    FakeHost host{healthy, false};
    const auto engine = sim::worker::make(&host, {}, fast_limits());
    REQUIRE_FALSE(engine.ok());
    CHECK(engine.error().code == "SIM-ENGINE-002");
    CHECK(engine.error().text.starts_with("simulation engine terminated"));
    CHECK(*host.terminated);
  }
  SECTION("another protocol") {
    FakeHost host{healthy, true, frames::kProtocolVersion + 1};
    const auto engine = sim::worker::make(&host, {}, fast_limits());
    REQUIRE_FALSE(engine.ok());
    CHECK(engine.error().code == "SIM-ENGINE-003");
    CHECK(*host.terminated);
  }
}

TEST_CASE("a malformed, unknown or oversize frame terminates the worker",
          "[cap:simulation-engine-embedding][req:Worker channel limits]") {
  struct Case {
    std::vector<std::byte> body;
    const char* code;
  };
  const std::vector<Case> cases = {
      {{std::byte{6}, std::byte{1}}, "SIM-ENGINE-004"},
      {{std::byte{77}}, "SIM-ENGINE-006"},
      {frames::encode(frames::Output{frames::Stream::output, std::string(200, 'x')}), "SIM-ENGINE-005"},
      {frames::encode(frames::Hello{}), "SIM-ENGINE-004"},  // a second hello
      {frames::encode(frames::Cmd{frames::Command::run}), "SIM-ENGINE-004"},
  };
  for (const Case& c : cases) {
    FakeHost host{healthy};
    sim::worker::Limits limits;
    limits.max_frame_bytes = 128;
    const auto engine = start(host, limits);
    Recorder recorder;
    engine->set_callbacks(recorder.callbacks());
    host.channel_->emit_raw(c.body);
    CHECK(host.channel_->terminated_);
    CHECK(recorder.saw(sim::EngineState::failed));
    const auto run = engine->run();
    REQUIRE_FALSE(run.ok());
    CHECK(run.error().code == c.code);
    CHECK(run.error().text.starts_with("simulation engine terminated"));
    CHECK(engine->vectors().error().code == c.code);
  }
}

TEST_CASE("inconsistent vector chunks are a fault",
          "[cap:simulation-engine-embedding][req:Worker channel limits]") {
  FakeHost host{healthy};
  const auto engine = start(host);
  host.channel_->emit(frames::VecChunk{"a", "t", false, 4, 0, {1.0}, {}});
  host.channel_->emit(frames::VecChunk{"a", "t", false, 4, 3, {1.0}, {}});  // a gap
  host.channel_->emit(frames::VectorsDone{1});
  CHECK(host.channel_->terminated_);
  CHECK(engine->vectors().error().code == "SIM-ENGINE-004");
}

TEST_CASE("Stuck worker: a missed heartbeat terminates the worker",
          "[cap:simulation-engine-embedding][req:Worker channel limits]") {
  FakeHost host{healthy};
  const auto engine = start(host, fast_limits());
  Recorder recorder;
  engine->set_callbacks(recorder.callbacks());
  // Beats keep it alive...
  for (int i = 0; i < 10; ++i) {
    host.channel_->emit(frames::Beat{static_cast<std::uint64_t>(i)});
    std::this_thread::sleep_for(50ms);
  }
  CHECK_FALSE(host.channel_->terminated_);
  // ...and silence ends it.
  for (int i = 0; i < 100 && !host.channel_->terminated_; ++i) {
    std::this_thread::sleep_for(20ms);
  }
  CHECK(host.channel_->terminated_);
  CHECK(recorder.saw(sim::EngineState::failed));
  CHECK(engine->run().error().code == "SIM-ENGINE-007");
}

TEST_CASE("the worker's exit fails the job with simulation engine terminated",
          "[cap:simulation-engine-embedding][req:Crash containment on desktop]") {
  FakeHost host{healthy};
  const auto engine = start(host);
  Recorder recorder;
  engine->set_callbacks(recorder.callbacks());
  host.channel_->emit(frames::Output{frames::Stream::error, "Error: something broke"});
  platform::WorkerExit exit;
  exit.signal = 11;
  host.channel_->exit(exit);
  CHECK(recorder.saw(sim::EngineState::failed));
  const auto load = engine->load({"* next"});
  REQUIRE_FALSE(load.ok());
  CHECK(load.error().code == "SIM-ENGINE-008");
  CHECK(load.error().text.find("signal 11") != std::string::npos);
  CHECK(load.error().text.find("Error: something broke") != std::string::npos);
}

TEST_CASE("a failed state from the worker is a fault",
          "[cap:simulation-engine-embedding][req:Cancellation and fault states]") {
  FakeHost host{healthy};
  const auto engine = start(host);
  host.channel_->emit(frames::StateChange{frames::State::failed});
  CHECK(host.channel_->terminated_);
  CHECK(engine->run().error().code == "SIM-ENGINE-008");
}

TEST_CASE("the channel limits can be lowered, never raised",
          "[cap:simulation-engine-embedding][req:Worker channel limits]") {
  sim::worker::Limits high;
  high.max_frame_bytes = frames::kMaxFrameBytes * 2;
  high.handshake = 60s;
  high.heartbeat_timeout = 60s;
  const sim::worker::Limits out = sim::worker::clamped(high);
  CHECK(out.max_frame_bytes == frames::kMaxFrameBytes);
  CHECK(out.handshake == 10s);
  CHECK(out.heartbeat_timeout == 10s);
  sim::worker::Limits low;
  low.heartbeat_timeout = 1s;
  CHECK(sim::worker::clamped(low).heartbeat_timeout == 1s);
}

// Regression: the worker's confinement notes arrive right after hello, before
// the owner can set callbacks; they were dropped and never reached the job log.
TEST_CASE("job-log lines sent before set_callbacks reach the first on_output",
          "[cap:simulation-engine-embedding][req:Worker confinement]") {
  FakeHost host{healthy};
  const auto engine = start(host);
  host.channel_->emit(frames::Output{frames::Stream::output, "confinement: applied"});
  Recorder recorder;
  engine->set_callbacks(recorder.callbacks());
  REQUIRE(recorder.output.size() == 1);
  CHECK(recorder.output[0] == "confinement: applied");
  host.channel_->emit(frames::Output{frames::Stream::output, "later"});
  CHECK(recorder.output.size() == 2);
}

// M9 R10 (Q-SIM-31): a pre-started engine gets state-only callbacks before
// any job; the confinement notes must still reach the first job's log.
TEST_CASE("job-log lines wait for the first on_output when earlier callbacks have none",
          "[cap:simulation-engine-embedding][req:Worker confinement]") {
  FakeHost host{healthy};
  const auto engine = start(host);
  std::vector<sim::EngineState> states;
  sim::EngineCallbacks warm;
  warm.on_state = [&states](sim::EngineState state) { states.push_back(state); };
  engine->set_callbacks(warm);
  host.channel_->emit(frames::Output{frames::Stream::output, "confinement: applied"});
  Recorder recorder;
  engine->set_callbacks(recorder.callbacks());
  REQUIRE(recorder.output.size() == 1);
  CHECK(recorder.output[0] == "confinement: applied");
  CHECK(states.empty());
}

// Regression (M9 R1 integration): error-stream lines lost their stream on the
// way to EngineCallbacks, so JobManager never saw an `Error` line of a worker.
TEST_CASE("Error stream classification: error-stream frames reach on_error, also from the backlog",
          "[cap:simulation-engine-embedding][req:Callback contract]") {
  FakeHost host{healthy};
  std::vector<std::string> errors;
  Recorder recorder;
  const auto engine = start(host);
  host.channel_->emit(frames::Output{frames::Stream::error, "Error: early"});
  sim::EngineCallbacks callbacks = recorder.callbacks();
  callbacks.on_error = [&errors](std::string_view line) { errors.emplace_back(line); };
  engine->set_callbacks(std::move(callbacks));
  host.channel_->emit(frames::Output{frames::Stream::error, "Error: unknown subckt: xinv"});
  host.channel_->emit(frames::Output{frames::Stream::output, "Note: plain"});
  CHECK(errors == std::vector<std::string>{"Error: early", "Error: unknown subckt: xinv"});
  CHECK(recorder.output == std::vector<std::string>{"Note: plain"});
}

// Regression: vector chunks before VectorsDone were kept without limit, so a
// faulty worker could grow the core's memory without bound.
TEST_CASE("Result vectors beyond the result budget are a fault",
          "[cap:simulation-engine-embedding][req:Crash containment on desktop]") {
  FakeHost host{healthy};
  sim::worker::Limits limits;
  limits.max_result_bytes = 1024;
  const auto engine = start(host, limits);
  Recorder recorder;
  engine->set_callbacks(recorder.callbacks());
  host.channel_->emit(frames::VecChunk{"time", "time", false, 64, 0, {0.0}, {}});  // 64 + 8 + 512 bytes
  CHECK_FALSE(host.channel_->terminated_);
  host.channel_->emit(frames::VecChunk{"v(out)", "voltage", false, 64, 0, {0.0}, {}});
  CHECK(host.channel_->terminated_);
  CHECK(recorder.saw(sim::EngineState::failed));
  CHECK(engine->vectors().error().code == "SIM-ENGINE-013");
  sim::worker::Limits high;
  high.max_result_bytes = std::uint64_t{1} << 40;
  CHECK(sim::worker::clamped(high).max_result_bytes == std::uint64_t{4} << 30);
}

// Regression: set_callbacks published the callbacks before it delivered the
// backlog, so a line the reader delivered meanwhile came before older ones.
TEST_CASE("Backlog lines reach on_output before any later line",
          "[cap:simulation-engine-embedding][req:Callback contract]") {
  FakeHost host{healthy};
  const auto engine = start(host);
  host.channel_->emit(frames::Output{frames::Stream::output, "note 1"});
  host.channel_->emit(frames::Output{frames::Stream::output, "note 2"});
  std::mutex mutex;
  std::vector<std::string> lines;
  std::thread reader;
  std::atomic<bool> sent{false};
  sim::EngineCallbacks callbacks;
  callbacks.on_output = [&](std::string_view line) {
    {
      std::lock_guard lock{mutex};
      lines.emplace_back(line);
    }
    if (line == "note 1") {
      // The reader thread sends a new line while the backlog is delivered.
      reader = std::thread([&host, &sent] {
        host.channel_->emit(frames::Output{frames::Stream::output, "live"});
        sent = true;
      });
      for (int i = 0; i < 20 && !sent; ++i) {
        std::this_thread::sleep_for(10ms);
      }
    }
  };
  engine->set_callbacks(std::move(callbacks));
  reader.join();
  std::lock_guard lock{mutex};
  CHECK(lines == std::vector<std::string>{"note 1", "note 2", "live"});
}

// M9 R2: Engine::load takes LoadOptions; the worker client used to send
// `setseed 1` and no initialisation commands whatever the job asked for.
TEST_CASE("load sends the job's initialisation commands and seed in the first load frame",
          "[cap:simulation-engine-embedding][req:Deterministic engine initialisation]") {
  FakeHost host{healthy};
  const auto engine = start(host);
  const sim::LoadOptions options{{"set ngbehavior=hsa", "set skywaterpdk"}, 1234};
  REQUIRE(engine->load({"* job", "R1 a 0 1k"}, options).ok());
  const std::vector<frames::Message> received = host.channel_->received();
  REQUIRE(received.size() == 1);
  const auto& load = std::get<frames::Load>(received[0]);
  CHECK(load.seed == 1234);
  CHECK(load.init_commands == std::vector<std::string>{"set ngbehavior=hsa", "set skywaterpdk"});
  CHECK(load.lines == std::vector<std::string>{"* job", "R1 a 0 1k"});
}

TEST_CASE("streamed data frames reach on_data", "[cap:simulation-engine-embedding][req:Callback contract]") {
  FakeHost host{healthy};
  const auto engine = start(host);
  std::mutex mutex;
  std::vector<std::pair<std::string, double>> seen;
  sim::EngineCallbacks callbacks;
  callbacks.on_data = [&](std::string_view vector, double value) {
    std::lock_guard lock{mutex};
    seen.emplace_back(std::string{vector}, value);
  };
  engine->set_callbacks(std::move(callbacks));
  host.channel_->emit(frames::Data{{{"time", 1e-9}, {"v(out)", 0.5}}});
  std::lock_guard lock{mutex};
  CHECK(seen == std::vector<std::pair<std::string, double>>{{"time", 1e-9}, {"v(out)", 0.5}});
}

// M9 R7 (task 13.3): "Chunked result transfer": the chunks of a vector are
// assembled in point order into Hefesto-owned storage, bit for bit (signed
// zero, subnormals, infinities and NaN payloads included).
namespace {

const std::vector<double>& awkward_values() {
  static const std::vector<double> values{-0.0,
                                          std::numeric_limits<double>::denorm_min(),
                                          std::numeric_limits<double>::infinity(),
                                          std::bit_cast<double>(std::uint64_t{0x7FF8000000000123ULL}),
                                          1.0 / 3.0,
                                          -1e308};
  return values;
}

void chunked(const frames::Message& message, FakeChannel& worker) {
  if (const auto* load = std::get_if<frames::Load>(&message)) {
    if ((load->flags & frames::kLoadLast) != 0) {
      worker.emit(frames::Reply{frames::kRequestLoad, true, ""});
    }
    return;
  }
  const auto& cmd = std::get<frames::Cmd>(message);
  worker.emit(frames::Reply{static_cast<std::uint8_t>(cmd.command), true, ""});
  if (cmd.command == frames::Command::run) {
    const std::vector<double>& v = awkward_values();
    const std::uint64_t n = v.size();
    worker.emit(frames::StateChange{frames::State::running});
    worker.emit(frames::VecChunk{"time", "time", false, n, 0, {v[0], v[1]}, {}});
    worker.emit(frames::VecChunk{"time", "time", false, n, 2, {v[2], v[3], v[4]}, {}});
    worker.emit(frames::VecChunk{"time", "time", false, n, 5, {v[5]}, {}});
    worker.emit(frames::VectorsDone{1});
    worker.emit(frames::StateChange{frames::State::loaded});
  }
}

}  // namespace

TEST_CASE("Vector chunks are assembled bit for bit in point order",
          "[cap:simulation-analyses-and-results][req:Chunked result transfer]") {
  FakeHost host{chunked};
  const auto engine = start(host);
  REQUIRE(engine->load({"* rc", "R1 a 0 1k"}).ok());
  REQUIRE(engine->run().ok());
  const auto vectors = engine->vectors();
  REQUIRE(vectors.ok());
  REQUIRE(vectors.value().size() == 1);
  const std::vector<double>& got = vectors.value()[0].real;
  const std::vector<double>& want = awkward_values();
  REQUIRE(got.size() == want.size());
  for (std::size_t i = 0; i < want.size(); ++i) {
    INFO(i);
    CHECK(std::bit_cast<std::uint64_t>(got[i]) == std::bit_cast<std::uint64_t>(want[i]));
  }
}

namespace {

// Q-SIM-33: a run's vectors in two rounds, the first sent while it ran.
void streamed(const frames::Message& message, FakeChannel& worker) {
  if (const auto* load = std::get_if<frames::Load>(&message)) {
    if ((load->flags & frames::kLoadLast) != 0) {
      worker.emit(frames::Reply{frames::kRequestLoad, true, ""});
    }
    return;
  }
  const auto& cmd = std::get<frames::Cmd>(message);
  worker.emit(frames::Reply{static_cast<std::uint8_t>(cmd.command), true, ""});
  if (cmd.command == frames::Command::run) {
    worker.emit(frames::StateChange{frames::State::running});
    worker.emit(frames::VecChunk{"time", "time", false, 2, 0, {0.0, 1.0}, {}});
    worker.emit(frames::VecChunk{"out", "voltage", false, 2, 0, {5.0, 6.0}, {}});
    worker.emit(frames::Progress{"tran", 50.0});
    worker.emit(frames::VecChunk{"time", "time", false, 3, 2, {2.0}, {}});
    worker.emit(frames::VecChunk{"out", "voltage", false, 3, 2, {7.0}, {}});
    worker.emit(frames::VecChunk{"vmax", "voltage", false, 1, 0, {7.0}, {}});
    worker.emit(frames::VectorsDone{3});
    worker.emit(frames::StateChange{frames::State::loaded});
  }
}

}  // namespace

TEST_CASE("Result vectors while a transient runs: later chunks continue each vector by name",
          "[cap:simulation-engine-embedding][req:Reading vectors during a run]") {
  FakeHost host{streamed};
  const auto engine = start(host);
  REQUIRE(engine->load({"* rc", "R1 a 0 1k"}).ok());
  REQUIRE(engine->run().ok());
  const auto vectors = engine->vectors();
  REQUIRE(vectors.ok());
  REQUIRE(vectors.value().size() == 3);
  CHECK(vectors.value()[0].name == "time");
  CHECK(vectors.value()[0].real == std::vector<double>{0.0, 1.0, 2.0});
  CHECK(vectors.value()[1].real == std::vector<double>{5.0, 6.0, 7.0});
  CHECK(vectors.value()[2].name == "vmax");
}

TEST_CASE("Result vectors while a transient runs: vectors_reset drops what the run sent before it",
          "[cap:simulation-engine-embedding][req:Reading vectors during a run]") {
  FakeHost host{healthy};
  const auto engine = start(host);
  host.channel_->emit(frames::VecChunk{"time", "time", false, 2, 0, {0.0, 1.0}, {}});
  host.channel_->emit(frames::VectorsReset{});
  host.channel_->emit(frames::VecChunk{"frequency", "frequency", false, 1, 0, {1.0}, {}});
  host.channel_->emit(frames::VectorsDone{1});
  CHECK_FALSE(host.channel_->terminated_);
  const auto vectors = engine->vectors();
  REQUIRE(vectors.ok());
  REQUIRE(vectors.value().size() == 1);
  CHECK(vectors.value()[0].name == "frequency");
}

TEST_CASE("Final vector retrieval: vectors of the same name in two plots stay apart (protocol 3)",
          "[cap:simulation-analyses-and-results][req:Final vector retrieval]") {
  // Regression (M9 R13): the chunks were keyed by name only, so `v(out)` of
  // `op1` and of `tran1` made one inconsistent vector set (a fault).
  FakeHost host{healthy};
  const auto engine = start(host);
  host.channel_->emit(frames::VecChunk{"v(out)", "voltage", false, 1, 0, {0.5}, {}, "op1"});
  host.channel_->emit(frames::VecChunk{"time", "time", false, 2, 0, {0.0, 1.0}, {}, "tran1"});
  host.channel_->emit(frames::VecChunk{"v(out)", "voltage", false, 2, 0, {0.0}, {}, "tran1"});
  host.channel_->emit(frames::VecChunk{"v(out)", "voltage", false, 2, 1, {0.9}, {}, "tran1"});
  host.channel_->emit(frames::VectorsDone{3});
  CHECK_FALSE(host.channel_->terminated_);
  const auto vectors = engine->vectors();
  REQUIRE(vectors.ok());
  REQUIRE(vectors.value().size() == 3);
  CHECK(vectors.value()[0].plot == "op1");
  CHECK(vectors.value()[0].real == std::vector<double>{0.5});
  CHECK(vectors.value()[2].plot == "tran1");
  CHECK(vectors.value()[2].real == std::vector<double>{0.0, 0.9});
}

TEST_CASE("Result vectors while a transient runs: a chunk of a vector never started is a fault",
          "[cap:simulation-engine-embedding][req:Worker channel limits]") {
  FakeHost host{healthy};
  const auto engine = start(host);
  host.channel_->emit(frames::VecChunk{"time", "time", false, 2, 0, {0.0, 1.0}, {}});
  host.channel_->emit(frames::VecChunk{"out", "voltage", false, 3, 2, {1.0}, {}});
  host.channel_->emit(frames::VectorsDone{1});
  CHECK(host.channel_->terminated_);
  CHECK(engine->vectors().error().code == "SIM-ENGINE-004");
}

TEST_CASE("Result vectors while a transient runs: a vector counts against the budget as it grows",
          "[cap:simulation-engine-embedding][req:Crash containment on desktop]") {
  FakeHost host{healthy};
  sim::worker::Limits limits;
  limits.max_result_bytes = 1024;
  const auto engine = start(host, limits);
  host.channel_->emit(frames::VecChunk{"time", "time", false, 1, 0, {0.0}, {}});  // 64 + 8 + 8 bytes
  host.channel_->emit(frames::VecChunk{"time", "time", false, 100, 1, std::vector<double>(99, 1.0), {}});
  CHECK_FALSE(host.channel_->terminated_);
  host.channel_->emit(frames::VecChunk{"time", "time", false, 200, 100, std::vector<double>(100, 2.0), {}});
  CHECK(host.channel_->terminated_);
  CHECK(engine->vectors().error().code == "SIM-ENGINE-013");
}

// M9 R11 (VIEWS, task 17.2): the worker's vectors_reset reaches the job
// manager, which voids the job's live points (JobRecord::live).
TEST_CASE("vectors_reset reaches on_vectors_reset",
          "[cap:simulation-ui-and-crossprobe][req:Live waveforms during a run]") {
  FakeHost host{healthy};
  const auto engine = start(host);
  std::atomic<int> resets{0};
  sim::EngineCallbacks callbacks;
  callbacks.on_vectors_reset = [&resets] { ++resets; };
  engine->set_callbacks(std::move(callbacks));
  host.channel_->emit(frames::VectorsReset{});
  CHECK(resets == 1);
  CHECK_FALSE(host.channel_->terminated_);
}

// rc1000 overhead (Q-SIM-39): a vector streamed while a transient runs is
// grown once to the length the last progress report projects (points so far
// over the fraction done, a sixteenth to spare, at most 8 times what it
// needs), not doubled round after round: each doubling copied the vector and
// faulted in fresh pages, and the copy the last points caused fell on the
// job's serial tail. The values are the ones sent, in order.
TEST_CASE("Result vectors while a transient runs: a vector grows once to its projected length",
          "[cap:simulation-engine-embedding][req:Crash containment on desktop]") {
  FakeHost host{healthy};
  const auto engine = start(host);
  std::vector<double> sent;
  const auto send = [&](double percent, std::uint64_t length) {
    if (percent > 0.0) {
      host.channel_->emit(frames::Progress{"tran", percent});
    }
    std::vector<double> values;
    for (std::uint64_t i = sent.size(); i < length; ++i) {
      values.push_back(static_cast<double>(i) * 0.5);
    }
    const std::uint64_t offset = sent.size();
    sent.insert(sent.end(), values.begin(), values.end());
    host.channel_->emit(frames::VecChunk{"time", "time", false, length, offset, std::move(values), {}});
  };
  send(20.0, 100);
  send(40.0, 200);   // 200 / 0.4 * 17 / 16 = 531.25 points projected
  send(60.0, 300);
  send(80.0, 400);
  send(-1.0, 500);   // the rest, after the run
  host.channel_->emit(frames::VectorsDone{1});
  auto vectors = engine->take_vectors();
  REQUIRE(vectors.ok());
  REQUIRE(vectors.value().size() == 1);
  CHECK(vectors.value()[0].real == sent);
  CHECK(vectors.value()[0].real.capacity() == 531);  // doubling would have reached 800

  SECTION("a tiny fraction done projects at most 8 times what is needed") {
    sent.clear();
    send(0.001, 10);
    send(0.002, 20);
    host.channel_->emit(frames::VectorsDone{1});
    auto small = engine->take_vectors();
    REQUIRE(small.ok());
    CHECK(small.value()[0].real == sent);
    CHECK(small.value()[0].real.capacity() == 160);
  }
  SECTION("without a progress report a vector grows as std::vector does") {
    sent.clear();
    send(-1.0, 100);
    send(-1.0, 101);
    host.channel_->emit(frames::VectorsDone{1});
    auto plain = engine->take_vectors();
    REQUIRE(plain.ok());
    CHECK(plain.value()[0].real == sent);
    CHECK(plain.value()[0].real.capacity() == 200);
  }
}

// Q-SIM-40: `result.raw` is written while a transient runs from what
// on_points reports: once per round of vectors, after the chunk of the last
// vector, the points every vector holds and the fraction done; a new set of
// vectors (the first chunk of a run, after vectors_reset or vectors_done)
// is reported with 0 points, voiding the earlier reports. The vectors are
// the ones received so far, on the reader thread.
TEST_CASE("Result vectors while a transient runs: on_points reports each round once every vector holds it",
          "[cap:simulation-engine-embedding][req:Crash containment on desktop]") {
  FakeHost host{healthy};
  const auto engine = start(host);
  struct Report {
    std::size_t vectors;
    std::size_t points;
    double fraction;
    bool operator==(const Report&) const = default;
  };
  std::vector<Report> reports;
  sim::EngineCallbacks callbacks;
  callbacks.on_points = [&](std::span<const sim::Vector> vectors, std::size_t points, double fraction) {
    reports.push_back(Report{vectors.size(), points, fraction});
    for (const sim::Vector& v : vectors) {
      CHECK(v.real.size() >= points);
    }
  };
  engine->set_callbacks(callbacks);
  const auto chunk = [&](const char* name, std::uint64_t from, std::uint64_t to) {
    std::vector<double> values;
    for (std::uint64_t i = from; i < to; ++i) {
      values.push_back(static_cast<double>(i));
    }
    host.channel_->emit(frames::VecChunk{name, "voltage", false, to, from, std::move(values), {}});
  };
  host.channel_->emit(frames::Progress{"tran", 25.0});
  chunk("time", 0, 10);
  chunk("out", 0, 10);  // the first round: a new set, reported with the second round
  CHECK(reports == std::vector<Report>{{1, 0, 0.25}});
  host.channel_->emit(frames::Progress{"tran", 50.0});
  chunk("time", 10, 20);
  CHECK(reports.size() == 1);  // the round is not over
  chunk("out", 10, 20);
  CHECK(reports.back() == Report{2, 20, 0.5});
  chunk("time", 20, 30);  // the rest, after the run
  chunk("out", 20, 30);
  CHECK(reports.back() == Report{2, 30, 0.5});
  host.channel_->emit(frames::VectorsDone{2});
  CHECK(reports.size() == 3);
  auto vectors = engine->take_vectors();
  REQUIRE(vectors.ok());
  CHECK(vectors.value()[1].real.size() == 30);

  SECTION("vectors_reset starts a new set") {
    chunk("time", 0, 5);
    chunk("out", 0, 5);
    chunk("time", 5, 8);
    chunk("out", 5, 8);
    host.channel_->emit(frames::VectorsReset{});
    chunk("time", 0, 4);
    CHECK(reports.size() == 6);
    CHECK(reports[3].points == 0);
    CHECK(reports[4] == Report{2, 8, 0.0});  // vectors_done ended the run: no fraction
    CHECK(reports[5].points == 0);
  }
  SECTION("without on_points nothing is reported") {
    engine->set_callbacks(sim::EngineCallbacks{});
    chunk("time", 0, 5);
    chunk("out", 0, 5);
    chunk("time", 5, 8);
    chunk("out", 5, 8);
    CHECK(reports.size() == 3);
  }
}
