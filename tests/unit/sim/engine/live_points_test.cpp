// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// JobRecord::live (M9 R11, task 17.2; simulation-ui-and-crossprobe "Live
// waveforms during a run"): the job manager keeps a running job's streamed
// (vector, value) points, at most kMaxLivePoints per vector (R10-SHELL-2),
// voids them on the worker's vectors_reset, and frees them when the job
// ends. The fake engine stays running until the test ends it; the test
// streams through the callbacks the manager gave it, as the worker's reader
// thread does.
//
// Owner: SIMENG.

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstddef>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/sim/engine/job_manager.hpp"

namespace diag = hefesto::diag;
namespace sim = hefesto::sim;

namespace {

/// The callbacks of the running engine, for the test thread.
struct Wire {
  std::mutex mutex;
  sim::EngineCallbacks callbacks;

  sim::EngineCallbacks get() {
    const std::lock_guard lock{mutex};
    return callbacks;
  }
};

class StreamingEngine final : public sim::Engine {
 public:
  explicit StreamingEngine(std::shared_ptr<Wire> wire) : wire_(std::move(wire)) {}

  void set_callbacks(sim::EngineCallbacks callbacks) override {
    const std::lock_guard lock{wire_->mutex};
    wire_->callbacks = std::move(callbacks);
  }
  diag::Status load(const std::vector<std::string>& /*deck*/, const sim::LoadOptions& /*options*/) override {
    wire_->get().on_state(sim::EngineState::loaded);
    return diag::Done{};
  }
  diag::Status run() override {
    wire_->get().on_state(sim::EngineState::running);  // runs until end_run()
    return diag::Done{};
  }
  diag::Status pause() override { return diag::Done{}; }
  diag::Status resume() override { return diag::Done{}; }
  diag::Status cancel() override {
    wire_->get().on_state(sim::EngineState::paused);
    return diag::Done{};
  }
  diag::Outcome<std::vector<sim::Vector>> vectors() const override {
    return std::vector<sim::Vector>{sim::Vector{"time", "time", false, {0.0, 1e-9}, {}},
                                    sim::Vector{"v(out)", "voltage", false, {0.0, 1.8}, {}}};
  }

 private:
  std::shared_ptr<Wire> wire_;
};

struct Fixture {
  std::shared_ptr<Wire> wire = std::make_shared<Wire>();
  sim::JobManager jobs{make_options(wire)};
  sim::JobId id;

  Fixture() {
    sim::PreparedDeck deck;
    deck.lines = {"* live", ".tran 1n 10n", ".end"};
    auto submitted = jobs.submit(std::move(deck), sim::JobOptions{"tb", "tt", std::nullopt});
    REQUIRE(submitted.ok());
    id = submitted.value();
    wait_for(sim::JobState::running);
  }

  static sim::JobManagerOptions make_options(const std::shared_ptr<Wire>& wire) {
    sim::JobManagerOptions o;
    o.make_engine = [wire]() -> diag::Outcome<std::unique_ptr<sim::Engine>> {
      return std::unique_ptr<sim::Engine>(std::make_unique<StreamingEngine>(wire));
    };
    o.pool = sim::PoolInputs{8, std::uint64_t{32} << 30, (std::uint64_t{4} << 30) + 1, std::nullopt};
    return o;
  }

  void wait_for(sim::JobState state) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (jobs.state(id) != state && std::chrono::steady_clock::now() < deadline) {
      jobs.poll_for(std::chrono::milliseconds(5));
    }
    REQUIRE(jobs.state(id) == state);
  }

  void stream(std::size_t points, double t0 = 0.0) {
    const sim::EngineCallbacks c = wire->get();
    for (std::size_t i = 0; i < points; ++i) {
      c.on_data("time", t0 + 1e-12 * static_cast<double>(i));
      c.on_data("v(out)", 0.5);
    }
  }

  [[nodiscard]] const sim::LivePoints& live() const { return jobs.record(id)->live; }
};

}  // namespace

TEST_CASE("A running job's streamed points are kept before it ends",
          "[cap:simulation-ui-and-crossprobe][req:Live waveforms during a run]") {
  Fixture f;
  CHECK(f.live().vectors.empty());
  f.stream(3);
  (void)f.jobs.poll();
  REQUIRE(f.jobs.state(f.id) == sim::JobState::running);
  const sim::LivePoints& live = f.live();
  REQUIRE(live.vectors.size() == 2);
  CHECK(live.vectors[0].name == "time");
  CHECK(live.vectors[0].type == "time");
  CHECK(live.vectors[0].real == std::vector<double>{0.0, 1e-12, 2e-12});
  CHECK(live.vectors[1].name == "v(out)");
  CHECK(live.vectors[1].type.empty());
  CHECK(live.vectors[1].real == std::vector<double>{0.5, 0.5, 0.5});
  const std::uint64_t serial = live.serial;

  f.stream(2, 3e-12);  // later points are appended
  (void)f.jobs.poll();
  CHECK(f.live().vectors[0].real.size() == 5);
  CHECK(f.live().serial != serial);

  // "Live then final": the final vectors replace the streamed points.
  f.wire->get().on_state(sim::EngineState::loaded);
  f.wait_for(sim::JobState::completed);
  CHECK(f.live().vectors.empty());
  REQUIRE(sim::result_vectors(*f.jobs.record(f.id)).size() == 2);
  CHECK(sim::result_vectors(*f.jobs.record(f.id))[1].real == std::vector<double>{0.0, 1.8});
}

TEST_CASE("Streamed points beyond the limit",
          "[cap:simulation-ui-and-crossprobe][req:Live waveforms during a run]") {
  Fixture f;
  const sim::EngineCallbacks c = f.wire->get();
  for (std::size_t i = 0; i < sim::kMaxLivePoints + 5; ++i) {
    c.on_data("time", static_cast<double>(i));
  }
  c.on_data("v(out)", 1.0);  // another vector still has room
  (void)f.jobs.poll();
  REQUIRE(f.live().vectors.size() == 2);
  CHECK(f.live().vectors[0].real.size() == sim::kMaxLivePoints);
  CHECK(f.live().vectors[0].real.back() == static_cast<double>(sim::kMaxLivePoints - 1));
  CHECK(f.live().vectors[1].real.size() == 1);
  CHECK(f.live().dropped == 5);
  f.wire->get().on_state(sim::EngineState::loaded);
  f.wait_for(sim::JobState::completed);
}

// Review fix: a dropped point did not mark the buffer fresh, so once every
// vector was at its limit (ngspice streams them together) and a poll had
// drained the last kept point, LivePoints::dropped stopped counting.
TEST_CASE("Streamed points beyond the limit are counted after a poll at the limit",
          "[cap:simulation-ui-and-crossprobe][req:Live waveforms during a run]") {
  Fixture f;
  const sim::EngineCallbacks c = f.wire->get();
  for (std::size_t i = 0; i < sim::kMaxLivePoints; ++i) {
    c.on_data("time", static_cast<double>(i));
  }
  (void)f.jobs.poll();
  REQUIRE(f.live().vectors.size() == 1);
  CHECK(f.live().vectors[0].real.size() == sim::kMaxLivePoints);
  CHECK(f.live().dropped == 0);
  for (std::size_t i = 0; i < 5; ++i) {
    c.on_data("time", 1.0);
  }
  (void)f.jobs.poll();
  CHECK(f.live().dropped == 5);
  CHECK(f.live().vectors[0].real.size() == sim::kMaxLivePoints);
  f.wire->get().on_state(sim::EngineState::loaded);
  f.wait_for(sim::JobState::completed);
}

TEST_CASE("vectors_reset voids the streamed points kept so far",
          "[cap:simulation-ui-and-crossprobe][req:Live waveforms during a run]") {
  Fixture f;
  f.stream(4);
  (void)f.jobs.poll();
  REQUIRE(f.live().vectors.size() == 2);
  const sim::EngineCallbacks c = f.wire->get();
  REQUIRE(c.on_vectors_reset);
  c.on_vectors_reset();
  c.on_data("frequency", 1e3);  // the next plot's points start a new set
  c.on_data("v(out)", 0.25);
  (void)f.jobs.poll();
  const sim::LivePoints& live = f.live();
  CHECK(live.resets == 1);
  REQUIRE(live.vectors.size() == 2);
  CHECK(live.vectors[0].name == "frequency");
  CHECK(live.vectors[0].type == "frequency");
  CHECK(live.vectors[0].real == std::vector<double>{1e3});
  CHECK(live.vectors[1].real == std::vector<double>{0.25});
  // A reset with nothing streamed after it leaves no points.
  c.on_vectors_reset();
  (void)f.jobs.poll();
  CHECK(f.live().vectors.empty());
  CHECK(f.live().resets == 2);
  f.wire->get().on_state(sim::EngineState::loaded);
  f.wait_for(sim::JobState::completed);
}
