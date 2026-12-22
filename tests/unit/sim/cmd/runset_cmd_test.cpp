// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The run-set options of `sim` (sweep, doe, runset, corners, mc) over the
// sim/runset library, with the fake engine of sim_fixture.hpp.
//
// Owner: SIMCMD.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/sim/cmd/codes.hpp"
#include "hefesto/sim/cmd/commands.hpp"
#include "sim_fixture.hpp"

namespace {

using hefesto::test::simcmd::Console;
namespace codes = hefesto::sim::cmd_codes;

std::size_t list_size(const hefesto::cmd::CommandResult& r) {
  return std::get<hefesto::cmd::Value::List>(r.value.data()).size();
}

// --- simulation-sweeps ---

TEST_CASE("Nested sweep from a script", "[cap:simulation-sweeps][req:Sweep command options]") {
  Console c;
  c.inverter_testbench();
  c.ok({"sweep", "add", "temp", "list", "-40", "27", "125"});
  c.ok({"sweep", "add", "supply", "lin", "0.9", "1.1", "-points", "3"});
  CHECK(c.ok({"sweep", "list"}) == "{temp list 3} {supply lin 3}");
  const std::string id = c.ok({"runset", "run", "-wait"});
  CHECK(c.ok({"runset", "status", id}) == "completed 9/9 1.0");
  CHECK(c.ok({"runset", "list"}) == id);
  CHECK(list_size(c.sim({"runset", "points", id})) == 9);
  CHECK(list_size(c.sim({"jobs"})) == 9);
}

TEST_CASE("Unknown factor syntax", "[cap:simulation-sweeps][req:Sweep command options]") {
  Console c;
  c.ok({"testbench", "new", "tb"});
  const std::string before = c.read("simulations/tb/testbench.json");
  CHECK(c.error({"doe", "lhs", "-points", "10", "param:wn:1"}) ==
        "Usage: sim doe <full|oat|lhs|random> [-points <n>] [-seed <s>] <factor\xE2\x80\xA6>");
  CHECK(c.read("simulations/tb/testbench.json") == before);
}

TEST_CASE("Sweep definitions are undoable and a run set without -wait is queued",
          "[cap:simulation-sweeps][req:Sweep command options]") {
  Console c;
  c.inverter_testbench();
  c.ok({"sweep", "add", "param:wn", "dec", "1", "100", "2"});
  REQUIRE(c.run("undo", {}).ok());
  CHECK(c.ok({"sweep", "list"}).empty());
  c.ok({"doe", "full", "param:wn:1:2:3"});
  const std::string id = c.ok({"runset", "run"});
  REQUIRE_FALSE(hefesto::sim::wait_for_jobs(c.editor.sim));
  CHECK(c.ok({"runset", "status", id}) == "completed 3/3 1.0");
  CHECK(c.error({"runset", "status", "nope"}) == "sim runset: no run set nope");
  CHECK(c.code({"sweep", "add", "corner", "list", "1"}) == "SIM-RUNSET-004");
}

TEST_CASE("A run set that does not complete raises with -wait", "[cap:simulation-sweeps][req:Sweep command options]") {
  Console c;
  c.inverter_testbench();
  c.ok({"extra", "add", "*", "fail-timestep"});
  c.ok({"sweep", "add", "temp", "list", "0", "1"});
  const std::string text = c.error({"runset", "run", "-wait"});
  CHECK(text.starts_with("sim: run set "));
  CHECK(text.ends_with(" failed"));
  CHECK(c.code({"runset", "run", "-wait"}) == codes::kRunSet);
}

// --- simulation-corners ---

TEST_CASE("Define a corner from a script", "[cap:simulation-corners][req:Corner command options]") {
  Console c;
  c.ok({"testbench", "new", "tb"});
  c.ok({"pdk", "sg13g2"});
  c.ok({"corners", "define", "slowcold", "mos=mos_ss", "-temp", "-40"});
  auto r = c.sim({"corners", "list"});
  REQUIRE(r.ok());
  bool found = false;
  for (const auto& line : std::get<hefesto::cmd::Value::List>(r.value.data())) {
    found = found || line.to_string() == "slowcold process mos_ss";
  }
  CHECK(found);
}

TEST_CASE("Unknown section", "[cap:simulation-corners][req:Corner command options]") {
  Console c;
  c.ok({"testbench", "new", "tb"});
  c.ok({"pdk", "sky130A"});
  CHECK(c.error({"corners", "define", "x", "proc=zz"}) == "sim corners: proc has no section zz");
}

TEST_CASE("Corner sets, run all, re-run failed and the matrix", "[cap:simulation-corners][req:Corner command options]") {
  Console c;
  c.inverter_testbench();
  CHECK(c.ok({"corners", "sets"}) == "{pvt *}");
  c.ok({"corners", "set", "mine", "tt", "ss", "-temp", "27", "-supply", "1"});
  c.ok({"corners", "select", "mine"});
  CHECK(c.ok({"corners", "sets"}) == "pvt {mine *}");
  const std::string id = c.ok({"corners", "run", "-wait"});
  CHECK(c.ok({"corners", "matrix", id}) == "{tt_27_1v8 pass} {ss_27_1v8 pass}");
  CHECK(c.code({"corners", "rerun", id}) == "SIM-RUNSET-018");  // nothing failed
  c.ok({"corners", "set", "tuples", "-tuples", "tt:-40:1", "ff:125:1.1"});
  c.ok({"corners", "select", "tuples"});
  CHECK(list_size(c.sim({"run", "-all", "-wait"})) == 2);
}

// M9 R10 fix: the duplicate check of `corners set` named the corner with a
// 1 V supply (`tt_27_1`) instead of the supply stimulus' volts.
TEST_CASE("A duplicate tuple is named with the supply stimulus' volts",
          "[cap:simulation-corners][req:User-defined corners and corner sets]") {
  Console c;
  c.inverter_testbench();
  CHECK(c.error({"corners", "set", "dup", "-tuples", "tt:27:1.0", "tt:27:1"}) ==
        "Duplicate corner tt_27_1v8 in corner set dup");
}

// --- simulation-monte-carlo ---

TEST_CASE("Script query of a seed", "[cap:simulation-monte-carlo][req:Monte Carlo command options]") {
  Console c;
  c.ok({"testbench", "new", "tb"});
  c.ok({"mc", "set", "-mode", "mismatch", "-seed", "1"});
  CHECK(c.ok({"mc", "seed", "2"}) == "1645304719");
  CHECK(c.ok({"mc"}) == "mode mismatch runs 100 seed 1 nominal on failed fail");
}

TEST_CASE("Invalid run count", "[cap:simulation-monte-carlo][req:Monte Carlo command options]") {
  Console c;
  c.ok({"testbench", "new", "tb"});
  const std::string before = c.read("simulations/tb/testbench.json");
  CHECK(c.error({"mc", "set", "-mode", "process", "-runs", "0"}) == "sim mc: runs must be between 1 and 100000");
  CHECK(c.read("simulations/tb/testbench.json") == before);
  CHECK(c.ok({"mc"}).empty());
}

TEST_CASE("Statistical parameters and mc run", "[cap:simulation-monte-carlo][req:Monte Carlo command options]") {
  Console c;
  c.inverter_testbench();
  c.ok({"mc", "param", "rsh", "agauss", "100", "5", "1"});
  CHECK(c.ok({"mc", "param", "list"}).find("rsh") != std::string::npos);
  c.ok({"mc", "param", "delete", "rsh"});
  CHECK(c.ok({"mc", "param", "list"}).empty());
  c.ok({"mc", "set", "-mode", "process", "-runs", "3"});
  const std::string id = c.ok({"mc", "run", "-wait"});
  CHECK(c.ok({"runset", "status", id}) == "completed 4/4 1.0");  // nominal + 3 samples
  c.ok({"mc", "off"});
  CHECK(c.ok({"mc"}).empty());
}

}  // namespace
