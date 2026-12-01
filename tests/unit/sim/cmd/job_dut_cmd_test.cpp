// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `sim` command's job submissions set Job::dut (M9 R5, SIMPROBE; the
// open item of M10 3D round 8): the layout cell of a layout source, nothing
// for the other sources, on single jobs and on run-set points. Layout
// sources cannot be prepared before task 13.4, so the layout case runs a
// point re-run against a testbench whose source was switched to a layout
// cell after its run set's deck was prepared.
//
// Owner: SIMPROBE.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/sim/probe/overlay_feed.hpp"
#include "sim_fixture.hpp"

namespace {

using hefesto::test::simcmd::Console;
namespace sim = hefesto::sim;

constexpr const char* kTags = "[cap:simulation-ui-and-crossprobe][req:Data feed to 3D overlays]";

}  // namespace

TEST_CASE("A netlist-source job has no DUT cell and keeps its vectors", kTags) {
  Console c;
  c.inverter_testbench();
  const std::string id = c.ok({"run", "-wait"});
  const sim::JobRecord* rec = c.editor.sim.jobs.record(id);
  REQUIRE(rec != nullptr);
  CHECK(rec->job.state == sim::JobState::completed);
  CHECK(rec->job.dut.empty());
  REQUIRE(rec->job.vectors != nullptr);
  CHECK(rec->job.vectors->size() == rec->vectors.size());
  // A spice source has no net-name map: the 3D feed says so.
  CHECK(sim::OverlayFeed{}.voltages(rec->job, 0.0).error().code == "SIM-PROBE-007");
}

TEST_CASE("Run-set points carry the layout DUT of their testbench", kTags) {
  Console c;
  c.inverter_testbench();
  c.ok({"extra", "add", "*", "fail-timestep"});
  c.ok({"sweep", "add", "temp", "list", "0", "1"});
  (void)c.sim({"runset", "run", "-wait"});  // both points fail
  const std::string set = c.ok({"runset", "list"});
  REQUIRE(c.editor.sim.run_sets.size() == 1);
  const std::string first = c.editor.sim.run_sets.front().records.front().job;
  REQUIRE(c.editor.sim.jobs.record(first) != nullptr);
  CHECK(c.editor.sim.jobs.record(first)->job.dut.empty());  // a netlist source

  // The testbench now simulates layout cell `inv`; a re-run point is a job
  // of that cell (it reuses the run set's prepared deck).
  REQUIRE(c.editor.sim.testbenches.size() == 1);
  c.editor.sim.testbenches.front().dut = sim::CircuitSource{sim::CircuitSource::Kind::layout, "inv"};
  const std::string rerun = c.ok({"runset", "rerun", set, "0"});
  REQUIRE(c.editor.sim.jobs.record(rerun) != nullptr);
  CHECK(c.editor.sim.jobs.record(rerun)->job.dut == "inv");
}
