// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `xschem` subcommands that read the hierarchy and the connectivity
// (capability schematic-command "xschem compatibility command", rows
// "xschem descend", "xschem resolved_net" and "xschem translate"; golden
// cases SCHEM-SIM-03 and SCHEM-PR-04, whose inputs are read here).
//
// Owner: CMD.

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "../sim/sim_support.hpp"
#include "cmd_fixture.hpp"

namespace tsim = hefesto::test::sim;
using hefesto::test::SchemSession;

namespace {

constexpr const char* kXschem = "[cap:schematic-command][req:xschem compatibility command]";

std::string read_file(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  std::ostringstream text;
  text << in.rdbuf();
  return text.str();
}

std::string caught(SchemSession& s, const std::string& script) {
  const auto result = s.tcl("list [catch {" + script + "} msg] $msg");
  REQUIRE(result.ok());
  return result.value.to_string();
}

std::string tcl(SchemSession& s, const std::string& script) {
  const auto result = s.tcl(script);
  INFO(SchemSession::message(result));
  REQUIRE(result.ok());
  return result.value.to_string();
}

// The SCHEM-SIM-03 inputs (tb.sch places x1 of stage.sym; stage.sch has the
// ports A and Y and the internal net MID) with tb.sch open.
void open_sim03(SchemSession& s) {
  const auto input = tsim::kGolden / "SCHEM-SIM-03/input";
  for (const char* name : {"tb.sch", "stage.sch", "stage.sym"}) s.folder().write(name, read_file(input / name));
  tsim::copy_devices(s.folder().path(), {"ipin.sym", "opin.sym", "res.sym", "lab_pin.sym"});
  REQUIRE(s.schematic({"open", s.folder().str("tb.sch")}).ok());
}

}  // namespace

// Scenario "Descend result and resolved nets", both modes. Regression:
// `xschem descend` returned the hierarchy path `.x1.` (xschem: `1`) and
// `xschem resolved_net` was not supported (SCHEM-SIM-03).
TEST_CASE("Descend result and resolved nets", kXschem) {
  for (const bool on : {true, false}) {
    INFO("xschem-compat " << (on ? "ON" : "OFF"));
    SchemSession s;
    s.project().compat.xschem_compat = on;
    open_sim03(s);
    CHECK(caught(s, "xschem unselect_all; xschem select instance x1; xschem descend") == "0 1");
    CHECK(tcl(s, "xschem get sch_path") == ".x1.");
    CHECK(tcl(s, "xschem resolved_net MID") == "x1.MID");
    CHECK(tcl(s, "xschem resolved_net A") == "IN");
    CHECK(tcl(s, "xschem resolved_net Y") == "OUT");
    CHECK(caught(s, "xschem resolved_net A B") == "1 {xschem resolved_net: wrong number of arguments}");
    REQUIRE(caught(s, "xschem go_back").starts_with("0 "));
    CHECK(tcl(s, "xschem resolved_net IN") == "IN");  // at the top: the name itself
  }
}

TEST_CASE("Descend with nothing selected", kXschem) {
  for (const bool on : {true, false}) {
    INFO("xschem-compat " << (on ? "ON" : "OFF"));
    SchemSession s;
    s.project().compat.xschem_compat = on;
    open_sim03(s);
    CHECK(caught(s, "xschem unselect_all; xschem descend") == "0 0");
    CHECK(tcl(s, "xschem get sch_path") == ".");
  }
}

TEST_CASE("xschem descend gives 0 without raising when it cannot descend", kXschem) {
  SchemSession s;
  open_sim03(s);
  // A label has no schematic; a name that is no instance; a label selected.
  CHECK(caught(s, "xschem descend 1 0 l1") == "0 0");
  CHECK(caught(s, "xschem descend 1 0 nosuch") == "0 0");
  CHECK(caught(s, "xschem unselect_all; xschem select instance l1; xschem descend") == "0 0");
  CHECK(tcl(s, "xschem get sch_path") == ".");
  // By name, without a selection.
  CHECK(caught(s, "xschem unselect_all; xschem descend 1 0 x1") == "0 1");
  CHECK(tcl(s, "xschem get sch_path") == ".x1.");
}

// Row "xschem resolved_net": without <net>, the net of the one selected wire,
// label or pin; any other selection gives the empty string.
TEST_CASE("resolved_net of the selection", kXschem) {
  SchemSession s;
  open_sim03(s);
  CHECK(caught(s, "xschem unselect_all; xschem resolved_net") == "0 {}");
  CHECK(caught(s, "xschem select wire 0; xschem resolved_net") == "0 IN");
  CHECK(caught(s, "xschem select wire 1; xschem resolved_net") == "0 {}");  // two wires
  REQUIRE(caught(s, "xschem unselect_all; xschem select instance x1; xschem descend") == "0 1");
  CHECK(caught(s, "xschem unselect_all; xschem select instance l1; xschem resolved_net") == "0 x1.MID");
  CHECK(caught(s, "xschem unselect_all; xschem select instance p1; xschem resolved_net") == "0 IN");
  CHECK(caught(s, "xschem unselect_all; xschem select instance R1; xschem resolved_net") == "0 {}");  // two pins
}

// M8 round 8 fix: any one-pin instance counted as "the one selected label
// or pin" (a noconn gave its net); only labels and ports do. Both modes.
TEST_CASE("resolved_net of a selected one-pin symbol that is no label", kXschem) {
  for (const bool on : {true, false}) {
    INFO("xschem-compat " << (on ? "ON" : "OFF"));
    SchemSession s;
    s.project().compat.xschem_compat = on;
    tsim::copy_devices(s.folder().path(), {"noconn.sym", "lab_pin.sym"});
    s.folder().write("nc.sch", "v {xschem version=3.4.8RC file_version=1.3}\nG {}\nK {}\nV {}\nS {}\nE {}\n"
                               "C {lab_pin.sym} 0 0 0 0 {name=l1 lab=sig}\n"
                               "C {noconn.sym} 0 0 0 0 {name=n1}\n");
    REQUIRE(s.schematic({"open", s.folder().str("nc.sch")}).ok());
    CHECK(caught(s, "xschem unselect_all; xschem select instance l1; xschem resolved_net") == "0 sig");
    CHECK(caught(s, "xschem unselect_all; xschem select instance n1; xschem resolved_net") == "0 {}");
  }
}

// Scenario "Translate with and without an instance", `@@<pin>` line of
// golden case SCHEM-PR-04. Regression: `@@P` was empty (xschem: `net1`).
TEST_CASE("xschem translate gives the net of a pin", kXschem) {
  for (const bool on : {true, false}) {
    INFO("xschem-compat " << (on ? "ON" : "OFF"));
    SchemSession s;
    s.project().compat.xschem_compat = on;
    s.folder().write("pr04.sch", read_file(tsim::kGolden / "SCHEM-PR-04/input/pr04.sch"));
    tsim::copy_devices(s.folder().path(), {"res.sym", "lab_pin.sym"});
    REQUIRE(s.schematic({"open", s.folder().str("pr04.sch")}).ok());
    CHECK(tcl(s, "xschem translate 0 {@@P}") == "net1");
    // A named net: a label on the wire from pin M of R1 (a wire's own `lab`
    // attribute is computed, it names nothing).
    s.folder().write("top.sch", "v {xschem version=3.4.8RC file_version=1.3}\nG {}\nK {}\nV {}\nS {}\nE {}\n"
                                "N 0 30 0 70 {}\n"
                                "C {res.sym} 0 0 0 0 {name=R1 value=1k}\n"
                                "C {lab_pin.sym} 0 70 0 0 {name=l1 lab=mid}\n");
    REQUIRE(s.schematic({"open", s.folder().str("top.sch")}).ok());
    CHECK(tcl(s, "xschem translate 0 {@@M}") == "mid");
    CHECK(tcl(s, "xschem translate 0 {@@nosuch}").empty());
  }
}

// M8 round 8 fix: each `@@<pin>` token re-read the symbols and rebuilt the
// connectivity of the whole level; one translate now builds it once.
TEST_CASE("xschem translate with many pin tokens builds the connectivity once", kXschem) {
  for (const bool on : {true, false}) {
    INFO("xschem-compat " << (on ? "ON" : "OFF"));
    SchemSession s;
    s.project().compat.xschem_compat = on;
    tsim::copy_devices(s.folder().path(), {"res.sym", "lab_pin.sym"});
    std::string sch = "v {xschem version=3.4.8RC file_version=1.3}\nG {}\nK {}\nV {}\nS {}\nE {}\n";
    for (int i = 0; i < 2000; ++i) {
      const std::string x = std::to_string(100 * i);
      sch += "C {res.sym} " + x + " 0 0 0 {name=R" + std::to_string(i) + " value=1k}\n";
      sch += "C {lab_pin.sym} " + x + " 30 0 0 {name=l" + std::to_string(i) + " lab=n" + std::to_string(i) + "}\n";
    }
    s.folder().write("many.sch", sch);
    REQUIRE(s.schematic({"open", s.folder().str("many.sch")}).ok());
    std::string tokens;
    std::string expected;
    for (int i = 0; i < 2000; ++i) {
      tokens += "@@M ";
      expected += "n0 ";
    }
    const auto start = std::chrono::steady_clock::now();
    CHECK(tcl(s, "xschem translate 0 {" + tokens + "}") == expected);
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds{10});
  }
}
