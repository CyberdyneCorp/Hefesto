// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Preparing a co-simulation (capability reliability-ir-drop, "Load current
// sources"; openspec/changes/m10-reliability task 9.2): the grid writer on
// hand-written DUT texts, and `irdrop -source cosim -prepare` with a fake
// engine that solves nothing: it answers a voltage for every grid node of
// the deck it was given.
//
// Owner: COSIM.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "../cmd/session_fixture.hpp"
#include "hefesto/sim/engine/job_manager.hpp"
#include "reliability/ir/cosim.hpp"

namespace rel = hefesto::reliability;
namespace cosim = hefesto::reliability::cosim;
namespace sim = hefesto::sim;
namespace diag = hefesto::diag;
using Catch::Approx;
using hefesto::test::relrun::has_code;
using hefesto::test::relrun::nfet_job;
using hefesto::test::relrun::Session;

#define COSIM "[cap:reliability-ir-drop][req:Load current sources]"

namespace {

bool has_line(const std::vector<std::string>& lines, const std::string& line) {
  return std::find(lines.begin(), lines.end(), line) != lines.end();
}

std::vector<std::string> split(const std::string& text) {
  std::istringstream in{text};
  std::vector<std::string> out;
  for (std::string line; std::getline(in, line);) {
    out.push_back(line);
  }
  return out;
}

/// VDD with nodes n0 -R- n1 and a load on n1.
cosim::GridNet grid(std::vector<std::string> terminals = {"s"}, double r_s = 0.0) {
  cosim::GridNet g;
  g.network.net = "VDD";
  g.network.nodes = {{"VDD.n0", 0.0, 0.0}, {"VDD.n1", 2.0, 1.0}};
  rel::AnalysisResistor r;
  r.a = 0;
  r.b = 1;
  r.ohms = 0.5;
  g.network.resistors = {r};
  rel::LoadPoint load;
  load.device = "M1000";
  load.node = 1;
  load.terminals = std::move(terminals);
  g.network.loads = {load};
  g.sources = {{0, r_s}, {0, r_s}};
  return g;
}

/// Answers node k of every grid net k mV away from its ideal voltage (VDD
/// 1.2 V falls, VSS rises), at two time points.
class GridEngine final : public sim::Engine {
 public:
  explicit GridEngine(std::vector<std::string>& deck) : seen_(deck) {}
  void set_callbacks(sim::EngineCallbacks callbacks) override { callbacks_ = std::move(callbacks); }
  diag::Status load(const std::vector<std::string>& deck, const sim::LoadOptions&) override {
    seen_ = deck;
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
    std::set<std::string> nodes;
    for (const std::string& line : seen_) {
      std::istringstream in{line};
      std::string name;
      std::string a;
      std::string b;
      in >> name >> a >> b;
      if (name.starts_with("Rgrid_")) {
        nodes.insert(a);
        nodes.insert(b);
      }
    }
    std::vector<sim::Vector> out{sim::Vector{"time", "time", false, {0.0, 1e-9}, {}, {}}};
    for (const std::string& node : nodes) {
      const double k = std::stod(node.substr(node.find(".g") + 2));
      const double v = node.starts_with("VDD") ? 1.2 - 0.001 * k : 0.001 * k;
      out.push_back(sim::Vector{"xdut." + node, "voltage", false, {v, v}, {}, {}});
    }
    return out;
  }

 private:
  std::vector<std::string>& seen_;
  sim::EngineCallbacks callbacks_;
};

void fake_engine(Session& s, std::vector<std::string>& deck) {
  sim::JobManagerOptions o;
  o.make_engine = [&deck]() -> diag::Outcome<std::unique_ptr<sim::Engine>> {
    return std::unique_ptr<sim::Engine>(std::make_unique<GridEngine>(deck));
  };
  o.pool = sim::PoolInputs{4, 0, 0, 1};
  s.editor.sim.jobs = sim::JobManager(std::move(o));
  s.editor.sim.engine = sim::EngineStatus::available;
}

/// Job `id` of testbench `tb`, as the result store writes it.
void base_job(Session& s, const std::string& id, const std::string& tb, const std::vector<sim::Vector>& vectors) {
  s.job(id, vectors);
  s.write("sim/" + id + "/job.json", R"({"id": ")" + id + R"(", "state": "completed", "testbench": ")" + tb +
                                         R"(", "corner": "default"})");
}

void layout_testbench(Session& s) {
  for (const char* line : {"sim testbench new tb", "sim dut layout core", "sim bind VDD vdd", "sim bind VSS 0",
                           "sim extra add \"Vdd vdd 0 1.2\"", "sim analysis add tran 1n 2n"}) {
    INFO(line);
    REQUIRE(s.run(line).ok());
  }
}

constexpr const char* kPrepare = "irdrop -source cosim -prepare -job j7 -net VDD=1.2 -net VSS:ground";

}  // namespace

TEST_CASE("the grid writer replaces a supply net by its network", COSIM) {
  const std::vector<std::string> dut{"* netlist", ".subckt core VDD VSS", "M1000 x g1 VDD VDD pfet w=1",
                                     "+  ad=1p", "C0 VDD VSS 1f", ".ends", ".subckt other VDD", "M1000 VDD a VDD b n",
                                     ".ends"};
  const auto out = cosim::write_grids(dut, "core", {grid({"s"}, 0.25)}, 0.01);
  REQUIRE(out.ok());
  const auto& lines = out.value().lines;
  CHECK(has_line(lines, "M1000 x g1 VDD.g1 VDD pfet w=1"));  // the bulk stays on the port
  CHECK(has_line(lines, "+  ad=1p"));
  CHECK(has_line(lines, "C0 VDD VSS 1f"));
  CHECK(has_line(lines, "Rgrid_VDD_0 VDD.g0 VDD.g1 0.5"));
  CHECK(has_line(lines, "Rsrc_VDD_0 VDD VDD.g0 0.25"));
  CHECK(has_line(lines, "Rsrc_VDD_1 VDD VDD.g0 0.25"));
  CHECK(has_line(lines, "M1000 VDD a VDD b n"));  // another subcircuit is not touched
  CHECK(std::find(lines.begin(), lines.end(), "Rgrid_VDD_0 VDD.g0 VDD.g1 0.5") <
        std::find(lines.begin(), lines.end(), ".ends"));
  REQUIRE(out.value().entries.size() == 2);
  CHECK(out.value().entries[1].spice_name == "VDD.g1");
  CHECK(out.value().entries[1].sim_name == "xdut.vdd.g1");
  CHECK(out.value().entries[1].layout_name == "VDD");
  CHECK(out.value().entries[1].point.point == hefesto::db::Point{200, 100});
}

TEST_CASE("ideal sources close no loop and extresist nodes count as the net", COSIM) {
  const std::vector<std::string> dut{".subckt core VDD", "M1000 VDD.t3 g1 VDD.n12 b nfet", ".ends"};
  const auto out = cosim::write_grids(dut, "core", {grid({"s", "d"})}, 0.01);
  REQUIRE(out.ok());
  CHECK(has_line(out.value().lines, "M1000 VDD.g1 g1 VDD.g1 b nfet"));
  CHECK(std::count_if(out.value().lines.begin(), out.value().lines.end(),
                      [](const std::string& l) { return l.starts_with("Vsrc_VDD_"); }) == 1);
}

TEST_CASE("a DUT text that does not match the network is refused", COSIM) {
  CHECK(cosim::write_grids({".subckt a VDD", ".ends"}, "core", {grid()}, 0.01).error().code == "REL-IR-006");
  CHECK(cosim::write_grids({".subckt core VDD", ".ends"}, "core", {grid()}, 0.01).error().code == "REL-IR-006");
  CHECK(cosim::write_grids({".subckt core VDD", "M1000 a b c d n", ".ends"}, "core", {grid()}, 0.01).error().code ==
        "REL-IR-006");
}

TEST_CASE("Prepared co-simulation", COSIM) {
  Session s;
  std::vector<std::string> deck;
  fake_engine(s, deck);
  layout_testbench(s);
  base_job(s, "j7", "tb", nfet_job(1.0));
  const auto r = s.run(kPrepare);
  if (!r.ok()) {
    FAIL(r.diagnostics.front().code + " " + r.diagnostics.front().text);
  }
  // The new job's DUT has both networks, and its transistors hang on them.
  const auto starts = [&](std::string_view head) {
    return std::count_if(deck.begin(), deck.end(), [&](const std::string& l) { return l.starts_with(head); });
  };
  CHECK(starts("Rgrid_VDD_0 VDD.g") == 1);
  CHECK(starts("Rgrid_VSS_0 VSS.g") == 1);
  CHECK(starts("M1000 VSS.g") == 1);
  CHECK(starts("M1001 x g1 VDD.g") == 1);
  CHECK(has_line(deck, ".save all"));
  // The run reads that job's node voltages; no grid is solved.
  const auto doc = nlohmann::json::parse(s.read("reliability/" + r.value.to_string() + "/run.json"));
  const std::string job = doc["job"].get<std::string>();
  CHECK(job != "j7");
  CHECK(doc["source"] == "cosim");
  CHECK(doc["supplies"][0]["solver"] == "none");
  CHECK(doc["supplies"][0]["maxDropV"].get<double>() > 0.0);
  // It is stored like any other job and usable by later runs.
  CHECK(split(s.read("sim/" + job + "/deck.spice")) == deck);
  const auto names = nlohmann::json::parse(s.read("sim/" + job + "/job.json"))["netMap"].dump();
  CHECK(names.find("xdut.vdd.g0") != std::string::npos);
  CHECK(s.run("irdrop -source cosim -job " + job + " -net VDD=1.2 -net VSS:ground").ok());
  CHECK(s.editor.sim.testbenches.front().extra_lines == std::vector<std::string>{"Vdd vdd 0 1.2"});
}

TEST_CASE("an unsuitable base job is refused and nothing is submitted (REL-IR-006)", COSIM) {
  Session s;
  std::vector<std::string> deck;
  fake_engine(s, deck);
  layout_testbench(s);
  const auto refused = [&] {
    const auto r = s.run(kPrepare);
    REQUIRE_FALSE(r.ok());
    CHECK(r.diagnostics.front().code == "REL-IR-006");
    CHECK(deck.empty());
  };
  base_job(s, "j7", "gone", nfet_job(1.0));  // no such testbench
  refused();
  base_job(s, "j7", "tb", {sim::Vector{"frequency", "frequency", false, {1.0, 10.0}, {}, {}}});
  refused();
  s.write("inv.spice", ".subckt inv A\nR1 A 0 1\n.ends\n");
  REQUIRE(s.run("sim dut netlist inv.spice inv").ok());
  base_job(s, "j7", "tb", nfet_job(1.0));
  refused();
  CHECK(s.run("irdrop -source sim -prepare -job j7 -net VDD=1.2").diagnostics.front().code == "REL-CMD-001");
}
