// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `sim meas`, `sim spec`, `sim stats` and the corner matrix with
// specifications (simulation-measurements-and-statistics "Measurement and
// statistics command options"; simulation-corners "Pass and fail per
// corner"), with the fake engine of sim_fixture.hpp (its transient `out`
// lies in [0, 1)). M9 R10, task 15.4.
//
// Owner: SIMMEAS.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/sim/meas/stats.hpp"
#include "sim_fixture.hpp"

namespace {

using hefesto::test::simcmd::Console;

std::size_t list_size(const hefesto::cmd::CommandResult& r) {
  return std::get<hefesto::cmd::Value::List>(r.value.data()).size();
}

std::string twenty_point_sweep(Console& c) {
  c.inverter_testbench();
  c.ok({"sweep", "add", "temp", "lin", "-40", "150", "-points", "20"});
  return c.ok({"runset", "run", "-wait"});
}

}  // namespace

TEST_CASE("Add a spec after a run",
          "[cap:simulation-measurements-and-statistics][req:Measurement and statistics command options]") {
  Console c;
  const std::string id = twenty_point_sweep(c);
  const int loads = c.host.loads.load();
  c.ok({"meas", "add", "vmax", "tran", "max", "v(out)"});
  c.ok({"meas", "add", "tpd", "tran", "delay", "v(out)", "0.5", "1", "either", "v(out)", "0.5", "last", "either"});
  c.ok({"spec", "add", "vmax", "max", "2"});
  const std::string all = c.ok({"stats", id, "vmax"});
  CHECK(all.starts_with("group all measurement vmax n 20 excluded 0 mean "));
  CHECK(all.find("usl 2.0 ") != std::string::npos);
  const auto y = hefesto::sim::wilson_yield(20, 20);
  CHECK(c.ok({"stats", "yield", id}) ==
        "yield 1.0 lo " + hefesto::cmd::Value{*y.lo}.to_string() + " hi " + hefesto::cmd::Value{*y.hi}.to_string());
  CHECK(c.host.loads.load() == loads);  // nothing ran again
  CHECK(list_size(c.sim({"stats", id})) == 2);  // one row per measurement
}

TEST_CASE("Yield from a script",
          "[cap:simulation-measurements-and-statistics][req:Measurement and statistics command options]") {
  Console c;
  const std::string id = twenty_point_sweep(c);
  c.ok({"meas", "add", "vmax", "tran", "max", "out"});
  c.ok({"spec", "add", "vmax", "max", "-1"});  // no point passes
  CHECK(c.ok({"stats", "yield", id}).starts_with("yield 0.0 lo 0.0 hi "));
  // Shortest round-trip reals (simulation-command; R10-SIM-2).
  CHECK(hefesto::cmd::Value{0.95}.to_string() == "0.95");
}

TEST_CASE("Measurement and specification definitions are stored and undoable",
          "[cap:simulation-measurements-and-statistics][req:Measurement and statistics command options]") {
  Console c;
  c.inverter_testbench();
  c.ok({"meas", "add", "vmax", "tran", "max", "v(out)", "-from", "1n"});
  c.ok({"meas", "expr", "half", "vmax", "/", "2"});
  CHECK(c.ok({"meas", "list"}) == "{vmax tran max v(out) -from 1e-09} {half = vmax / 2}");
  CHECK(c.read("simulations/inv_tran/testbench.json").find("\"definition\": \"half = vmax / 2\"") != std::string::npos);
  CHECK(c.error({"meas", "expr", "bad", "zz", "+", "1"}) == "Measure bad: unknown name zz");
  CHECK(c.error({"meas", "add", "vmax", "tran", "min", "v(out)"}) == "Measure vmax: duplicate name");
  CHECK(c.error({"meas", "delete", "vmax"}).find("unknown name vmax") != std::string::npos);  // `half` names it
  c.ok({"spec", "add", "half", "range", "0", "1", "-corners", "tt*", "-scale", "2"});
  c.ok({"spec", "override", "half", "ss_*", "max", "3"});
  CHECK(c.ok({"spec", "list"}) == "{half range 0 1 -scale 2 -corners tt* override ss_* max 3}");
  CHECK(c.error({"spec", "add", "nope", "max", "1"}) == "sim spec: no measurement nope");
  CHECK(c.error({"spec", "add", "half", "range", "2", "1"}) == "sim spec: range needs lo < hi");
  REQUIRE(c.run("undo", {}).ok());
  CHECK(c.ok({"spec", "list"}) == "{half range 0 1 -scale 2 -corners tt*}");
  c.ok({"meas", "delete", "half"});
  CHECK(c.ok({"spec", "list"}).empty());  // its specification goes with it
  CHECK(c.ok({"meas", "list"}) == "{vmax tran max v(out) -from 1e-09}");
  c.ok({"spec", "add", "vmax", "max", "100p"});
  c.ok({"spec", "add", "vmax", "max", "120p"});  // replaces the first (R10-SIM-6)
  CHECK(c.ok({"spec", "list"}) == "{vmax max 1.2e-10}");
}

TEST_CASE("meas eval returns each value or its no-value reason",
          "[cap:simulation-measurements-and-statistics][req:Measurement and statistics command options]") {
  Console c;
  c.inverter_testbench();
  const std::string job = c.ok({"run", "-wait"});
  c.ok({"meas", "add", "vmax", "tran", "max", "v(out)"});
  c.ok({"meas", "add", "never", "tran", "cross", "v(out)", "5", "1", "rise"});
  const std::string out = c.ok({"meas", "eval", job});
  CHECK(out.starts_with("vmax "));
  CHECK(out.find("never {novalue: no crossing of 5 (rise, k=1)}") != std::string::npos);
  CHECK(c.code({"meas", "eval", "nojob"}) == "SIM-CMD-006");
}

TEST_CASE("Statistics export and correlation",
          "[cap:simulation-measurements-and-statistics][req:Measurement and statistics command options]") {
  Console c;
  const std::string id = twenty_point_sweep(c);
  c.ok({"meas", "add", "vmax", "tran", "max", "v(out)"});
  c.ok({"spec", "add", "vmax", "range", "0", "1"});
  c.ok({"stats", "export", id, "stats.csv", "-format", "statistics"});
  CHECK(c.read("stats.csv").starts_with(
      "group,measurement,n,excluded,mean,std,min,p25,median,p75,max,lsl,usl,cp,cpk,yield,yield_lo,yield_hi\n"
      "all,vmax,20,0,"));
  c.ok({"stats", "export", id, "points.csv"});
  CHECK(c.read("points.csv").starts_with("index,job,state,temp,vmax,vmax:result,verdict\n0,"));
  c.ok({"stats", "export", id, "all.json", "-format", "json"});
  CHECK(c.read("all.json").find("\"statistics\"") != std::string::npos);
  CHECK_FALSE(c.ok({"stats", "corr", id, "vmax", "temp"}).empty());
  CHECK(c.error({"stats", "corr", id, "vmax", "nocol"}) == "sim stats corr: no column nocol");
  CHECK(c.error({"stats", "nors"}) == "sim stats: no run set nors");
}

// Regression (M9 R10 integration): the JSON export read runset.json from
// sim/<id>/ instead of the run-set folder, so `runSet` was always null.
TEST_CASE("The JSON export carries the stored runset.json",
          "[cap:simulation-measurements-and-statistics][req:Measurement and statistics command options]") {
  Console c;
  c.inverter_testbench();
  c.ok({"meas", "add", "vmax", "tran", "max", "v(out)"});
  c.ok({"sweep", "add", "temp", "list", "-40", "27"});
  const std::string id = c.ok({"runset", "run", "-keep", "none", "-wait"});
  c.ok({"stats", "export", id, "all.json", "-format", "json"});
  const std::string json = c.read("all.json");
  CHECK(json.find("\"runSet\": null") == std::string::npos);
  CHECK(json.find("\"keep\": \"none\"") != std::string::npos);
}

TEST_CASE("Corner verdicts use the specifications", "[cap:simulation-corners][req:Pass and fail per corner]") {
  Console c;
  c.inverter_testbench();
  c.ok({"meas", "add", "vmax", "tran", "max", "v(out)"});
  c.ok({"spec", "add", "vmax", "max", "-1"});
  c.ok({"spec", "override", "vmax", "ss_*", "max", "2"});
  c.ok({"corners", "set", "mine", "tt", "ss", "-temp", "27", "-supply", "1"});
  c.ok({"corners", "select", "mine"});
  const std::string id = c.ok({"corners", "run", "-wait"});
  const std::string matrix = c.ok({"corners", "matrix", id});
  CHECK(matrix.starts_with("{tt_27_1v8 fail "));
  CHECK(matrix.find("{ss_27_1v8 pass ") != std::string::npos);
  CHECK(c.ok({"corners", "rerun", id}).size() > 0);  // the failing tt corner runs again
}

// M9 R10 (task 15.1): the command writes the run-set folder of "Run set
// storage" once every point is final, with the measurements in points.csv
// and result.raw as `-keep` allows.
TEST_CASE("runset run -wait stores the run-set folder", "[cap:simulation-sweeps][req:Run set storage]") {
  Console c;
  c.inverter_testbench();
  c.ok({"meas", "add", "vmax", "tran", "max", "v(out)"});
  c.ok({"spec", "add", "vmax", "max", "-1"});  // every point fails its specification
  c.ok({"sweep", "add", "temp", "list", "-40", "27", "125"});
  const std::string id = c.ok({"runset", "run", "-keep", "none", "-wait"});
  const std::string folder = "simulations/inv_tran/" + id + "/";
  CHECK(c.read(folder + "runset.json").find("\"keep\": \"none\"") != std::string::npos);
  CHECK(c.read(folder + "points.csv").starts_with("index,job,state,temp,vmax\n0,"));
  CHECK_FALSE(c.read(folder + "base.spice").empty());
  for (const char* p : {"p0", "p1", "p2"}) {
    CHECK(c.services.files().exists(folder + p + "/job.json"));
    CHECK(c.services.files().exists(folder + p + "/log.txt"));
  }
  CHECK(c.services.files().exists(folder + "p0/result.raw"));  // point 0 always keeps it
  CHECK_FALSE(c.services.files().exists(folder + "p1/result.raw"));
}

// R10-PERF-3 (M9 R13): `-keep none` held every point's whole result in
// hefesto-cli's memory until the run set ended (~83 MB per point of the
// 1 000-element ladder). Once a point ends, only what its retention and
// measurements need is kept: the scale (no measurement reads `out` here);
// point 0 keeps its whole result, which its result.raw stores.
TEST_CASE("runset run -keep none frees each point's unneeded vectors", "[cap:simulation-sweeps][req:Run set storage]") {
  Console c;
  c.inverter_testbench();
  c.ok({"sweep", "add", "temp", "list", "-40", "27", "125"});
  const std::string id = c.ok({"runset", "run", "-keep", "none", "-wait"});
  const auto rows = c.sim({"runset", "points", id});
  REQUIRE(rows.ok());
  const auto& list = std::get<hefesto::cmd::Value::List>(rows.value.data());
  REQUIRE(list.size() == 3);
  std::vector<std::size_t> sizes;
  for (const auto& row : list) {
    const std::string job = std::get<hefesto::cmd::Value::List>(row.data())[1].to_string();
    const auto* rec = c.editor.sim.jobs.record(job);
    REQUIRE(rec != nullptr);
    sizes.push_back(hefesto::sim::result_vectors(*rec).size());
  }
  CHECK(sizes == std::vector<std::size_t>{2, 1, 1});
  CHECK(c.read("simulations/inv_tran/" + id + "/p0/result.raw").find("No. Variables: 2") != std::string::npos);
}

TEST_CASE("Only measured vectors kept by the command", "[cap:simulation-sweeps][req:Measured waveform retention]") {
  Console c;
  c.inverter_testbench();
  c.ok({"meas", "add", "vmax", "tran", "max", "v(out)"});
  c.ok({"sweep", "add", "temp", "list", "27", "125"});
  const std::string id = c.ok({"runset", "run", "-keep", "measured", "-wait"});
  const std::string raw = c.read("simulations/inv_tran/" + id + "/p1/result.raw");
  CHECK(raw.find("No. Variables: 2") != std::string::npos);  // the scale and out
  CHECK(c.error({"runset", "run", "-keep", "some"}).starts_with("Usage: sim runset"));
}
