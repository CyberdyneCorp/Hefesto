// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The run-set, corner, Monte Carlo and yield views of the Waveforms tab (M9
// R11, task 17.2; board Waveforms.dc.html pin 11). The run sets are run by
// the `sim` command with the fake engine of the sim command tests, so the
// views show the same numbers as `sim stats` and `sim corners matrix`.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "../sim/cmd/sim_fixture.hpp"
#include "hefesto/shell/runset_view.hpp"

using namespace hefesto;
using namespace hefesto::shell;
using hefesto::test::simcmd::Console;

TEST_CASE("The run-set view lists each point with its state, measurements and verdict",
          "[cap:simulation-sweeps][req:Sweep result views]") {
  Console c;
  CHECK(runset_view(c.editor.sim).notice == "No run set: sim runset run, sim corners run or sim mc run");
  c.inverter_testbench();
  c.ok({"meas", "add", "vmax", "tran", "max", "v(out)"});
  c.ok({"spec", "add", "vmax", "max", "2"});
  c.ok({"sweep", "add", "temp", "list", "-40", "27", "125"});
  const std::string id = c.ok({"runset", "run", "-wait"});
  const RunSetView view = runset_view(c.editor.sim);
  CHECK(view.run_set == id);
  CHECK(view.testbench == "inv_tran");
  CHECK(view.columns == std::vector<std::string>{"Point", "State", "vmax", "Spec"});
  REQUIRE(view.rows.size() == 3);
  CHECK(view.rows[0].point == "-40");
  CHECK(view.rows[0].state == "● done");
  REQUIRE(view.rows[0].values.size() == 1);
  CHECK(view.rows[0].values[0] != "–");
  CHECK(view.rows[0].spec == "● pass");  // the fake's values are below 1 V
  CHECK(view.corners.empty());          // no corner dimension
  CHECK_FALSE(view.histogram);          // no Monte Carlo dimension
  REQUIRE(view.specs.size() == 1);
  CHECK(view.specs[0].limit == "< 2");
  CHECK(view.specs[0].passes == "3 / 3");
  CHECK(view.yield_line.starts_with("yield "));
  CHECK(view.yield_line.ends_with(" (3 / 3) · vmax < 2"));
  CHECK(runset_view(c.editor.sim, "nope").notice == "No run set nope");
}

TEST_CASE("The corner view shows each corner's verdict from the specifications",
          "[cap:simulation-corners][req:Corner matrix]") {
  Console c;
  c.inverter_testbench();
  c.ok({"meas", "add", "vmax", "tran", "max", "v(out)"});
  c.ok({"spec", "add", "vmax", "max", "-1"});
  c.ok({"spec", "override", "vmax", "ss_*", "max", "2"});
  c.ok({"corners", "set", "mine", "tt", "ss", "-temp", "27", "-supply", "1"});
  c.ok({"corners", "select", "mine"});
  const std::string id = c.ok({"corners", "run", "-wait"});
  const RunSetView view = runset_view(c.editor.sim, id);
  REQUIRE(view.corners.size() == 2);
  CHECK(view.corner_columns.front() == "Corner");
  CHECK(view.corners[0].corner == "tt_27_1v8");
  CHECK(view.corners[0].verdict == "fail");
  CHECK(view.corners[1].corner == "ss_27_1v8");
  CHECK(view.corners[1].verdict == "pass");
  CHECK(view.rows[0].point == "tt_27_1v8");
  CHECK(view.rows[0].spec == "■ fail");
  CHECK(view.specs[0].passes == "1 / 2");
}

TEST_CASE("The Monte Carlo view draws the histogram of the counted samples",
          "[cap:simulation-measurements-and-statistics][req:Histograms]") {
  Console c;
  c.inverter_testbench();
  c.ok({"mc", "param", "rsh", "agauss", "100", "5", "1"});
  c.ok({"mc", "set", "-mode", "process", "-runs", "8"});
  c.ok({"meas", "add", "vmax", "tran", "max", "v(out)"});
  c.ok({"spec", "add", "vmax", "range", "0", "1"});
  const std::string id = c.ok({"mc", "run", "-wait"});
  const RunSetView view = runset_view(c.editor.sim, id);
  REQUIRE(view.rows.size() == 9);  // the nominal sample and 8 samples
  REQUIRE(view.histogram);
  CHECK(view.histogram->measurement == "vmax");
  std::size_t total = 0;
  for (const HistogramBar& b : view.histogram->bars) total += b.count;
  CHECK(total == 8);  // the nominal sample is shown, not counted
  CHECK(view.histogram->limits == std::vector<double>{0.0, 1.0});
  CHECK(view.histogram->summary.starts_with("n = 8 · mean "));
  CHECK(view.specs[0].limit == "0 .. 1");
}

TEST_CASE("Specification limits are written as the board shows them",
          "[cap:simulation-measurements-and-statistics][req:Specifications]") {
  CHECK(limit_text(sim::Limit{sim::Limit::Kind::max, 60e-12, 0.0, std::nullopt}) == "< 60p");
  CHECK(limit_text(sim::Limit{sim::Limit::Kind::min, 1.0, 0.0, std::nullopt}) == "> 1");
  CHECK(limit_text(sim::Limit{sim::Limit::Kind::target, 40e-12, 5e-12, std::nullopt}) == "40p ± 5p");
}
