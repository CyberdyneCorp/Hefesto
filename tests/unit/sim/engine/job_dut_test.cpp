// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// What sim::JobManager records on a job for the probes and the 3D feed
// (M9 R5, SIMPROBE): Job::dut from JobOptions::dut or the deck's DUT (the
// open item of M10 3D round 8: the current-density overlay binds only runs
// of the rendered cell), Job::resistors from the deck, and the shared copy
// of a completed job's vectors.
//
// Owner: SIMPROBE (additive to SIMENG's job manager).

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/sim/engine/job_manager.hpp"

namespace diag = hefesto::diag;
namespace sim = hefesto::sim;

namespace {

constexpr const char* kTags = "[cap:simulation-ui-and-crossprobe][req:Data feed to 3D overlays]";

/// Runs every deck at once to a one-point plot.
class QuickEngine final : public sim::Engine {
 public:
  void set_callbacks(sim::EngineCallbacks callbacks) override { callbacks_ = std::move(callbacks); }
  diag::Status load(const std::vector<std::string>&, const sim::LoadOptions&) override {
    callbacks_.on_state(sim::EngineState::loaded);
    return diag::Done{};
  }
  diag::Status run() override {
    callbacks_.on_state(sim::EngineState::running);
    callbacks_.on_state(sim::EngineState::loaded);
    return diag::Done{};
  }
  diag::Status pause() override { return diag::make("SIM-ENGINE-010", "no analysis is running"); }
  diag::Status resume() override { return diag::make("SIM-ENGINE-011", "engine busy"); }
  diag::Status cancel() override { return diag::Done{}; }
  diag::Outcome<std::vector<sim::Vector>> vectors() const override {
    return std::vector<sim::Vector>{sim::Vector{"xdut.a", "voltage", false, {1.0}, {}},
                                    sim::Vector{"xdut.b", "voltage", false, {0.5}, {}}};
  }

 private:
  sim::EngineCallbacks callbacks_;
};

sim::JobManager manager() {
  sim::JobManagerOptions o;
  o.make_engine = []() -> diag::Outcome<std::unique_ptr<sim::Engine>> {
    return std::unique_ptr<sim::Engine>(std::make_unique<QuickEngine>());
  };
  o.pool = sim::PoolInputs{4, 0, 0, 1};
  return sim::JobManager(std::move(o));
}

sim::JobOptions options(std::string testbench, std::string dut = {}) {
  sim::JobOptions o;
  o.testbench = std::move(testbench);
  o.corner = "tt";
  o.dut = std::move(dut);
  return o;
}

sim::PreparedDeck deck(std::vector<std::string> lines = {"* title", ".op", ".end"}) {
  sim::PreparedDeck d;
  d.lines = std::move(lines);
  return d;
}

void settle(sim::JobManager& jobs, const sim::JobId& id) {
  for (int i = 0; i < 2000 && jobs.state(id) != sim::JobState::completed && jobs.state(id) != sim::JobState::failed;
       ++i) {
    jobs.poll_for(std::chrono::milliseconds(5));
  }
}

}  // namespace

TEST_CASE("A layout-source job carries its DUT cell; other sources none", kTags) {
  sim::JobManager jobs = manager();
  const auto layout = jobs.submit(deck(), options("tb_layout", "inv"));
  const auto spice = jobs.submit(deck(), options("tb_spice"));
  REQUIRE(layout.ok());
  REQUIRE(spice.ok());
  CHECK(jobs.record(layout.value())->job.dut == "inv");
  CHECK(jobs.record(spice.value())->job.dut.empty());

  sim::Testbench tb;
  tb.dut = sim::CircuitSource{sim::CircuitSource::Kind::layout, "inv"};
  CHECK(sim::layout_dut(tb) == "inv");
  for (const auto kind :
       {sim::CircuitSource::Kind::schematic, sim::CircuitSource::Kind::spice, sim::CircuitSource::Kind::raw}) {
    tb.dut = sim::CircuitSource{kind, "inv.spice"};
    CHECK(sim::layout_dut(tb).empty());
  }
}

// Fix pass (review of PR #155): a job without JobOptions::dut takes the DUT
// of the deck it runs (PreparedDeck::dut, which a run-set point's deck
// copies from its run set's), so a point re-run after the testbench's DUT
// changed is still tagged with the cell its deck and map describe.
TEST_CASE("Run-set points carry the DUT of their deck", kTags) {
  sim::JobManager jobs = manager();
  sim::PreparedDeck buf = deck();
  buf.dut = "buf";
  sim::JobOptions point = options("tb");
  point.run_set_point = "rs1-p0";
  const auto a = jobs.submit(buf, point);
  point.run_set_point = "rs2-p0";  // a deck of another source: no DUT
  const auto b = jobs.submit(deck(), point);
  point.run_set_point = "rs1-p1";
  point.dut = "inv";  // an explicit DUT wins
  const auto c = jobs.submit(buf, point);
  REQUIRE((a.ok() && b.ok() && c.ok()));
  CHECK(jobs.record(a.value())->job.dut == "buf");
  CHECK(jobs.record(b.value())->job.dut.empty());
  CHECK(jobs.record(c.value())->job.dut == "inv");
}

TEST_CASE("A completed job shares its vectors and keeps the deck's resistor edges", kTags) {
  sim::JobManager jobs = manager();
  sim::NetNameEntry a{"a", "a", "xdut.a", {}, ""};
  sim::NetNameEntry b{"a", "a.n1", "xdut.a.n1", {}, "a.n1"};
  sim::PreparedDeck d = deck({"* title", ".subckt cell a", "R1 a a.n1 10 w=0.5u", "Rx a other 5", ".ends",
                              "Xdut a cell", ".op", ".end"});
  d.names = sim::NetNameMap{{a, b}};
  const auto id = jobs.submit(std::move(d), options("tb", "cell"));
  REQUIRE(id.ok());
  const sim::Job& queued = jobs.record(id.value())->job;
  CHECK(queued.vectors == nullptr);
  REQUIRE(queued.resistors != nullptr);
  REQUIRE(queued.resistors->size() == 1);
  CHECK(queued.resistors->front().name == "R1");
  CHECK(queued.resistors->front().ohms == 10.0);

  settle(jobs, id.value());
  const sim::JobRecord* rec = jobs.record(id.value());
  REQUIRE(rec->job.state == sim::JobState::completed);
  REQUIRE(rec->job.vectors != nullptr);
  CHECK(rec->job.vectors->size() == sim::result_vectors(*rec).size());
  CHECK(rec->job.vectors->front().name == "xdut.a");

  // A deck without a map (raw or spice source) reads no resistors.
  const auto raw = jobs.submit(deck({"* raw", "R1 a b 1k", ".op", ".end"}), options("tb_raw"));
  REQUIRE(raw.ok());
  CHECK(jobs.record(raw.value())->job.resistors == nullptr);
}
