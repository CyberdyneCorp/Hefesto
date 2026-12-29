// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// IR-drop supplies, loads and analysis on hand-built networks (capability
// reliability-ir-drop; openspec/changes/m10-reliability tasks 6.1-6.4):
// "Ports as sources", "Missing currents", "Window average", "Oversized
// current table", "Two-node ladder", "Ladder branch currents", "Budget
// violation", REL-IR-03 and REL-IR-09.
//
// Owner: IR.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include "fixture.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/db/label.hpp"
#include "hefesto/reliability/devcur/devcur.hpp"
#include "hefesto/reliability/ir/analysis.hpp"
#include "hefesto/reliability/ir/loads.hpp"
#include "hefesto/reliability/ir/supply.hpp"

namespace rel = hefesto::reliability;
namespace db = hefesto::db;
namespace diag = hefesto::diag;
using Catch::Approx;
using hefesto::test::rel::env;

#define SUPPLIES "[cap:reliability-ir-drop][req:Supply definitions]"
#define LOADS "[cap:reliability-ir-drop][req:Load current sources]"
#define STATIC "[cap:reliability-ir-drop][req:Static analysis]"
#define DYNAMIC "[cap:reliability-ir-drop][req:Dynamic analysis]"
#define BRANCH "[cap:reliability-ir-drop][req:Branch currents]"
#define BUDGET "[cap:reliability-ir-drop][req:Drop budget and violations]"
#define LIMITS "[cap:reliability-ir-drop][req:Reliability input limits]"

namespace {

db::Label port(const std::string& net, db::PortUse use, db::Rect rect) {
  db::Label l;
  l.text = net;
  l.type = env().type("metal1");
  l.rect = rect;
  l.port_directions = db::kPortNorth;
  l.port_use = use;
  return l;
}

/// The LAD ladder: source at node 0, 1 Ω resistors 0-1 and 1-2, a device
/// load at nodes 1 and 2.
rel::AnalysisResistor resistor(std::size_t a, std::size_t b, double ohms) {
  rel::AnalysisResistor r;
  r.a = a;
  r.b = b;
  r.ohms = ohms;
  return r;
}

rel::AnalysisNetwork ladder() {
  rel::AnalysisNetwork n;
  n.net = "VDD";
  for (int k = 0; k < 3; ++k) {
    n.nodes.push_back(rel::AnalysisNode{"VDD.n" + std::to_string(k), static_cast<double>(k), 0.0});
  }
  n.resistors.push_back(resistor(0, 1, 1.0));
  n.resistors.push_back(resistor(1, 2, 1.0));
  n.loads.push_back(rel::LoadPoint{"M1", 1, false, "nfet", 1.0, {"s"}});
  n.loads.push_back(rel::LoadPoint{"M2", 2, false, "nfet", 1.0, {"s"}});
  return n;
}

rel::NetInput ladder_input(const rel::AnalysisNetwork& n, double load_a, double rs = 0.0) {
  rel::NetInput in;
  in.network = &n;
  in.supply.net = "VDD";
  in.supply.polarity = rel::Polarity::power;
  in.supply.volts = 1.8;
  in.supply.sources.push_back(rel::SourcePoint{"VDD", {}, 0, rs});
  in.source_nodes.push_back(0);
  in.loads.per_load = {rel::Waveform{{}, {load_a}}, rel::Waveform{{}, {load_a}}};
  return in;
}

rel::IrResult solve(const std::vector<rel::NetInput>& nets, diag::CollectingSink& sink, bool dynamic = false) {
  rel::AnalysisSettings s;
  s.dynamic = dynamic;
  auto r = rel::analyse(nets, s, sink);
  if (!r.ok()) {
    FAIL(r.error().code + " " + r.error().text);
  }
  return r.value();
}

}  // namespace

TEST_CASE("Ports as sources", SUPPLIES) {
  auto cell = std::make_unique<db::CellDef>("core", env().technology->plane_count());
  cell->labels().push_back(port("VPWR", db::PortUse::power, db::Rect{0, 0, 10, 10}));
  cell->labels().push_back(port("VPWR", db::PortUse::power, db::Rect{90, 0, 100, 10}));
  cell->labels().push_back(port("VGND", db::PortUse::ground, db::Rect{50, 0, 60, 10}));
  cell->labels().push_back(port("A", db::PortUse::signal, db::Rect{20, 0, 30, 10}));
  const std::vector<rel::SupplyRequest> options{{"VPWR", 1.8, std::nullopt, std::nullopt, {}}};
  auto supplies = rel::resolve_supplies(rel::cell_ports(*cell), {}, options, false);
  REQUIRE(supplies.ok());
  REQUIRE(supplies.value().size() == 2);
  const rel::Supply& vgnd = supplies.value()[0];
  const rel::Supply& vpwr = supplies.value()[1];
  CHECK(vpwr.net == "VPWR");
  CHECK(vpwr.polarity == rel::Polarity::power);
  CHECK(vpwr.volts == 1.8);
  CHECK(vpwr.sources.size() == 2);
  CHECK(vgnd.net == "VGND");
  CHECK(vgnd.polarity == rel::Polarity::ground);
  CHECK(vgnd.volts == 0.0);
  CHECK(vgnd.sources.size() == 1);
}

TEST_CASE("supplies: options select nets and override the setup file; REL-IR-001 without a source", SUPPLIES) {
  const std::vector<rel::PortInfo> ports{{"VDD", db::PortUse::power, db::Rect{0, 0, 1, 1}, 0},
                                         {"VSS", db::PortUse::ground, db::Rect{5, 0, 6, 1}, 0}};
  const std::vector<rel::SupplyRequest> setup{{"VDD", 1.2, std::nullopt, 0.05, {}}};
  const std::vector<rel::SupplyRequest> options{{"VDD", 1.8, std::nullopt, std::nullopt, {}}};
  auto only = rel::resolve_supplies(ports, setup, options, true);
  REQUIRE(only.ok());
  REQUIRE(only.value().size() == 1);
  CHECK(only.value()[0].volts == 1.8);                // the option wins
  CHECK(only.value()[0].budget_v == 0.05);            // the setup file fills the rest
  auto from_setup = rel::resolve_supplies(ports, setup, {}, false);
  REQUIRE(from_setup.ok());
  CHECK(from_setup.value().size() == 1);  // the setup file's nets
  auto missing = rel::resolve_supplies(ports, {}, {{"VCC", 3.3, rel::Polarity::power, std::nullopt, {}}}, true);
  REQUIRE_FALSE(missing.ok());
  CHECK(missing.error().code == "REL-IR-001");
  CHECK(missing.error().text.find("VCC") != std::string::npos);
  auto no_volts = rel::resolve_supplies(ports, {}, {}, false);
  REQUIRE_FALSE(no_volts.ok());
  CHECK(no_volts.error().code == "REL-CMD-001");  // VDD needs its V_nom
}

TEST_CASE("Window average", STATIC) {
  const rel::Waveform w{{0.0, 1e-9, 2e-9, 3e-9}, {0.0, 20e-3, 20e-3, 0.0}};
  CHECK(rel::window_average(w, 0.0, 3e-9) * 1e3 == Approx(13.333).margin(5e-4));
  // Interpolated window ends: [0.5, 2.5] ns gives 10, 20, 20, 10 at 0.5, 1, 2, 2.5.
  CHECK(rel::window_average(w, 0.5e-9, 2.5e-9) * 1e3 == Approx(17.5));
  CHECK(rel::window_average(rel::Waveform{{}, {4e-3}}, 0.0, 1.0) == 4e-3);
}

TEST_CASE("Missing currents", LOADS) {
  const rel::AnalysisNetwork n = ladder();
  rel::DeviceCurrentMap map;
  map.devices["nfet"].terminals["s"] = rel::TerminalVector{"@m.{inst}[is]", 1.0};
  // A job run with mode `all`: node voltages, no device currents.
  const std::vector<hefesto::sim::Vector> vectors{{"time", "time", false, {0.0, 1e-9}, {}, {}},
                                                  {"v(xdut.vdd)", "voltage", false, {1.8, 1.8}, {}, {}}};
  auto loads = rel::sim_loads(n, map, vectors);
  REQUIRE_FALSE(loads.ok());
  CHECK(loads.error().code == "REL-IR-004");
  CHECK(loads.error().text.find("enable \"save currents\" and run again") != std::string::npos);
}

TEST_CASE("REL-IR-09: the missing-current list names up to 20 devices and the total", LOADS) {
  rel::AnalysisNetwork n = ladder();
  n.loads.clear();
  for (int k = 0; k < 25; ++k) {
    n.loads.push_back(rel::LoadPoint{"M" + std::to_string(1000 + k), 1, false, "nfet", 1.0, {"s"}});
  }
  auto loads = rel::sim_loads(n, rel::DeviceCurrentMap{}, {{"time", "time", false, {0.0}, {}, {}}});
  REQUIRE_FALSE(loads.ok());
  const std::string& text = loads.error().text;
  CHECK(text.find("25 device(s)") != std::string::npos);
  CHECK(text.find("M1019") != std::string::npos);
  CHECK(text.find("M1020") == std::string::npos);  // the 21st name is not listed
  CHECK(text.find(", ...") != std::string::npos);
}

TEST_CASE("sim loads read the mapped vectors with their signs", LOADS) {
  const rel::AnalysisNetwork n = ladder();
  rel::DeviceCurrentMap map;
  map.devices["nfet"].terminals["s"] = rel::TerminalVector{"@m.{inst}[is]", -1.0};
  const std::vector<hefesto::sim::Vector> vectors{{"time", "time", false, {0.0, 1e-9}, {}, {}},
                                                  {"@m.xdut.m1[is]", "current", false, {-1e-3, -2e-3}, {}, {}},
                                                  {"@m.xdut.m2[is]", "current", false, {-3e-3, -4e-3}, {}, {}}};
  auto loads = rel::sim_loads(n, map, vectors);
  REQUIRE(loads.ok());
  CHECK_FALSE(loads.value().estimated);
  CHECK(loads.value().per_load[0].i == std::vector<double>{1e-3, 2e-3});
  CHECK(loads.value().per_load[1].i == std::vector<double>{3e-3, 4e-3});
  CHECK(loads.value().per_load[1].t == std::vector<double>{0.0, 1e-9});
}

TEST_CASE("estimate loads: MOSFETs by W ratio, other devices equally, marked estimated", LOADS) {
  rel::AnalysisNetwork n = ladder();
  n.loads[0].width_um = 1.0;
  n.loads[1].width_um = 3.0;
  n.loads.push_back(rel::LoadPoint{"R0", 2, false, "res", 0.0, {"s"}});
  const rel::NetLoads loads = rel::estimate_loads(n, 0.03, rel::Polarity::power);
  CHECK(loads.estimated);
  CHECK(loads.per_load[0].i.front() == Approx(0.03 * (2.0 / 3.0) * 0.25));
  CHECK(loads.per_load[1].i.front() == Approx(0.03 * (2.0 / 3.0) * 0.75));
  CHECK(loads.per_load[2].i.front() == Approx(0.01));
  CHECK(rel::estimate_loads(n, 0.03, rel::Polarity::ground).per_load[2].i.front() == Approx(-0.01));
}

TEST_CASE("table loads and malformed tables", LOADS) {
  auto table = rel::parse_current_table("device,current_A\nM1, 0.002\nM2,1e-3\nX9,5\n", "t.csv");
  REQUIRE(table.ok());
  const rel::NetLoads loads = rel::table_loads(ladder(), table.value());
  CHECK(loads.estimated);
  CHECK(loads.per_load[0].i.front() == 0.002);
  CHECK(loads.per_load[1].i.front() == 0.001);
  auto bad = rel::parse_current_table("device,current_A\nM1;3\n", "t.csv");
  REQUIRE_FALSE(bad.ok());
  CHECK(bad.error().code == "REL-IR-007");
}

TEST_CASE("Oversized current table", LIMITS) {
  std::string text = "device,current_A\n";
  text.reserve(16'000'000);
  for (int k = 0; k < 1'000'001; ++k) {
    text += "M";
    text += std::to_string(k);
    text += ",1e-6\n";
  }
  auto table = rel::parse_current_table(text, "big.csv");
  REQUIRE_FALSE(table.ok());
  CHECK(table.error().code == "REL-LIMIT-003");
  CHECK(table.error().text.find("big.csv") != std::string::npos);
  CHECK(table.error().text.find("1000000 rows") != std::string::npos);
  CHECK(table.error().text.find("no load current is applied") != std::string::npos);
  rel::Limits small;
  small.current_table_bytes = 8;
  auto bytes = rel::parse_current_table(text, "big.csv", small);
  REQUIRE_FALSE(bytes.ok());
  CHECK(bytes.error().code == "REL-LIMIT-003");
}

TEST_CASE("Two-node ladder: the IR run's drops and supply summary", STATIC) {
  const rel::AnalysisNetwork n = ladder();
  diag::CollectingSink sink;
  const rel::IrResult r = solve({ladder_input(n, 10e-3)}, sink);
  const rel::SupplyResult& s = r.supplies.front();
  CHECK(s.drop[0] == Approx(0.0).margin(1e-15));
  CHECK(s.drop[1] == Approx(0.020));
  CHECK(s.drop[2] == Approx(0.030));
  CHECK(1.8 - s.drop[2] == Approx(1.770));
  CHECK(s.max_drop_v == Approx(0.030));
  CHECK(s.max_node == std::optional<std::size_t>{2});
  CHECK(s.mean_load_drop_v == Approx(0.025));
  CHECK(s.total_current_a == Approx(0.020));
  CHECK(s.violations == 0);
  CHECK(s.budget_v == Approx(0.09));
}

TEST_CASE("Ladder branch currents: the IR run keeps one value per resistor", BRANCH) {
  const rel::AnalysisNetwork n = ladder();
  diag::CollectingSink sink;
  const rel::IrResult r = solve({ladder_input(n, 10e-3)}, sink);
  const rel::SupplyResult& s = r.supplies.front();
  REQUIRE(s.branch.size() == 2);
  CHECK(s.branch[0].front() == Approx(0.020));
  CHECK(s.branch[1].front() == Approx(0.010));
}

TEST_CASE("Budget violation", BUDGET) {
  const rel::AnalysisNetwork n = ladder();
  diag::CollectingSink sink;
  const rel::IrResult r = solve({ladder_input(n, 40e-3)}, sink);
  const auto ds = sink.take();
  std::vector<diag::Diagnostic> violations;
  for (const auto& d : ds) {
    if (d.code == "REL-IR-010") {
      violations.push_back(d);
    }
  }
  REQUIRE(violations.size() == 1);
  CHECK(violations[0].severity == diag::Severity::warning);
  CHECK(violations[0].text.find("device M2 on VDD") != std::string::npos);
  CHECK(violations[0].text.find("drop 120.0000 mV") != std::string::npos);
  CHECK(violations[0].text.find("budget of 90.0000 mV") != std::string::npos);
  CHECK(r.supplies.front().violations == 1);
  CHECK(r.supplies.front().devices[1].violation);
}

TEST_CASE("REL-IR-03: LAD with 40 mA loads reports the device at node 2", BUDGET) {
  const rel::AnalysisNetwork n = ladder();
  diag::CollectingSink sink;
  const rel::IrResult r = solve({ladder_input(n, 40e-3)}, sink);
  const rel::SupplyResult& s = r.supplies.front();
  CHECK(s.drop[2] == Approx(0.120));
  CHECK(s.devices[1].device == "M2");
  CHECK(s.devices[1].node == 2);
  CHECK(s.devices[0].drop_v == Approx(0.080));
  CHECK_FALSE(s.devices[0].violation);
  bool summary = false;
  for (const auto& d : sink.take()) {
    summary = summary || (d.code == "REL-IR-011" && d.text.find("1 violating device") != std::string::npos);
  }
  CHECK(summary);
}

TEST_CASE("violations are ordered by drop over the run; ground budgets use the power supply", BUDGET) {
  const rel::AnalysisNetwork vdd = ladder();
  rel::AnalysisNetwork vss = ladder();
  vss.net = "VSS";
  for (auto& node : vss.nodes) {
    node.name = "VSS" + node.name.substr(3);
  }
  vss.loads[0].device = "M2";
  vss.loads[1].device = "M1";
  rel::NetInput ground = ladder_input(vss, -41e-3);
  ground.supply.net = "VSS";
  ground.supply.polarity = rel::Polarity::ground;
  ground.supply.volts = 0.0;
  diag::CollectingSink sink;
  const rel::IrResult r = solve({ladder_input(vdd, 40e-3), ground}, sink);
  CHECK(r.supplies[1].budget_v == Approx(0.09));  // 5 % of the largest power V_nom
  CHECK(r.supplies[1].drop[2] == Approx(0.123));  // V(n) - V_nom with the return current
  std::vector<std::string> order;
  for (const auto& d : sink.take()) {
    if (d.code == "REL-IR-010") {
      order.push_back(d.text.substr(0, d.text.find(':')));
    }
  }
  CHECK(order == std::vector<std::string>{"device M1 on VSS", "device M2 on VDD"});
}

TEST_CASE("Source resistance through the IR analysis", STATIC) {
  const rel::AnalysisNetwork n = ladder();
  diag::CollectingSink sink;
  const rel::IrResult r = solve({ladder_input(n, 10e-3, 0.5)}, sink);
  CHECK(r.supplies.front().drop[0] == Approx(0.010));
  CHECK(r.supplies.front().drop[2] == Approx(0.040));
}

TEST_CASE("a dynamic run keeps each node's maximum drop and its first time", DYNAMIC) {
  const rel::AnalysisNetwork n = ladder();
  rel::NetInput in = ladder_input(n, 0.0);
  const rel::Waveform w{{0.0, 1e-9, 2e-9, 3e-9}, {0.0, 10e-3, 10e-3, 0.0}};
  in.loads.per_load = {w, w};
  diag::CollectingSink sink;
  const rel::IrResult r = solve({in}, sink, true);
  const rel::SupplyResult& s = r.supplies.front();
  CHECK(s.times == std::vector<double>{0.0, 1e-9, 2e-9, 3e-9});
  CHECK(s.drop[2] == Approx(0.030));
  CHECK(s.drop_time[2] == 1e-9);
  REQUIRE(s.branch[0].size() == 4);
  CHECK(s.branch[0][2] == Approx(0.020));
  CHECK(s.budget_v == Approx(0.18));  // 10 % for dynamic runs
}

TEST_CASE("a dynamic run above the time-point limit fails before solving", LIMITS) {
  const rel::AnalysisNetwork n = ladder();
  rel::NetInput in = ladder_input(n, 1e-3);
  rel::AnalysisSettings s;
  s.dynamic = true;
  s.t1 = 0.0;
  s.t2 = 1e-6;
  s.step = 1e-9;
  s.limits.dynamic_time_points = 100;
  diag::CollectingSink sink;
  auto r = rel::analyse({in}, s, sink);
  REQUIRE_FALSE(r.ok());
  CHECK(r.error().code == "REL-LIMIT-007");
}

TEST_CASE("min/max decimation keeps at most the requested samples and the extremes", DYNAMIC) {
  std::vector<double> v(10'000);
  for (std::size_t k = 0; k < v.size(); ++k) {
    v[k] = std::sin(static_cast<double>(k) * 0.01);
  }
  v[4321] = 5.0;
  const auto kept = rel::decimate_min_max(v, 2000);
  CHECK(kept.size() <= 2000);
  CHECK(std::find(kept.begin(), kept.end(), std::size_t{4321}) != kept.end());
  CHECK(std::is_sorted(kept.begin(), kept.end()));
  CHECK(rel::decimate_min_max({1.0, 2.0}, 2000).size() == 2);
}
