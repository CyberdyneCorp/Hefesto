// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `schematic deck [<file>]` and `schematic vector <net> [-path <path>]`
// (capability schematic-command "Subcommand table", rows `deck` and
// `vector`; scenarios "Deck of the active testbench", "Vector name of a net
// below the top", and the `deck` clause of "Simulator options before M9").
// The options reach SIMINT's build_deck() and vector_name(); they need no
// simulator and are M8's (M8 round 10: both rows were in the table but the
// options were missing).
//
// Owner: CMD.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "../sim/sim_support.hpp"
#include "cmd_fixture.hpp"

using hefesto::test::SchemSession;
namespace tsim = hefesto::test::sim;

namespace {

constexpr const char* kTable = "[cap:schematic-command][req:Subcommand table]";

constexpr const char* kHeader = "v {xschem version=3.4.8RC file_version=1.3}\nG {}\nK {}\nV {}\nS {}\nE {}\n";

// A testbench with a resistor from `in` to GND and a `.control` block that
// writes a raw file.
void open_testbench(SchemSession& s) {
  tsim::copy_devices(s.folder().path() / "w", {"res.sym", "lab_pin.sym", "gnd.sym", "code.sym"});
  s.folder().write("w/tb.sch", std::string{kHeader} +
                                   "C {res.sym} 0 0 0 0 {name=R1 value=1k}\n"
                                   "C {lab_pin.sym} 0 -30 0 0 {name=l1 lab=in}\n"
                                   "C {gnd.sym} 0 30 0 0 {name=l2 lab=GND}\n"
                                   "C {code.sym} 100 0 0 0 {name=s1 only_toplevel=false "
                                   "value=\".control\nop\nwrite tb.raw\n.endc\"}\n");
  REQUIRE(s.schematic({"open", s.folder().str("w/tb.sch")}).ok());
}

std::string read_file(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  std::ostringstream text;
  text << in.rdbuf();
  return text.str();
}

}  // namespace

// Scenario "Deck of the active testbench", both modes: the element lines of
// the hier netlist and the `.control` block with its `write` turned into a
// capture point; with a file, the file is written and its path returned.
// The M9 options fail first and change nothing ("Simulator options before
// M9": `schematic deck` still returns the deck text).
TEST_CASE("Deck of the active testbench", kTable) {
  for (const bool compat : {true, false}) {
    CAPTURE(compat);
    SchemSession s;
    s.project().compat.xschem_compat = compat;
    open_testbench(s);
    CHECK_FALSE(s.schematic({"annotate", "on"}).ok());
    const auto deck = s.schematic({"deck"});
    INFO(SchemSession::message(deck));
    REQUIRE(deck.ok());
    const std::string text = deck.value.to_string();
    CHECK(text.find("\nR1 in GND 1k\n") != std::string::npos);
    CHECK(text.find("\necho hefesto-capture 0\n") != std::string::npos);
    CHECK(text.find("\nwrite ") == std::string::npos);
    CHECK(text.ends_with(".end\n"));
    const auto written = s.schematic({"deck", s.folder().str("tb.spice")});
    REQUIRE(written.ok());
    const std::filesystem::path file = s.folder().path() / "tb.spice";
    CHECK(std::filesystem::path{written.value.to_string()} == std::filesystem::absolute(file).lexically_normal());
    CHECK(read_file(file) == text);
    CHECK_FALSE(s.schem().documents.back().document.modified);
  }
}

TEST_CASE("schematic deck of a testbench that does not netlist fails with SCHEM-SIM-004", kTable) {
  SchemSession s;
  tsim::copy_devices(s.folder().path() / "w", {"lab_pin.sym"});
  // Two labels on one wire: a short, an error of the netlist run.
  s.folder().write("w/short.sch", std::string{kHeader} + "N 0 0 100 0 {}\n"
                                                         "C {lab_pin.sym} 0 0 0 0 {name=l1 lab=A}\n"
                                                         "C {lab_pin.sym} 100 0 0 0 {name=l2 lab=B}\n");
  REQUIRE(s.schematic({"open", s.folder().str("w/short.sch")}).ok());
  const auto deck = s.schematic({"deck", s.folder().str("short.spice")});
  REQUIRE_FALSE(deck.ok());
  CHECK(deck.raises);
  CHECK(deck.diagnostics.back().code == "SCHEM-SIM-004");
  CHECK_FALSE(std::filesystem::exists(s.folder().path() / "short.spice"));
  CHECK(SchemSession::message(s.schematic({"deck", "a", "b"})) == "Usage: schematic deck [<file>]");
}

// Scenario "Vector name of a net below the top" on the testbench of golden
// case SCHEM-SIM-03 (instance x1 of stage.sym; internal net MID, ports A
// and Y connected to IN and OUT at the top), both modes.
TEST_CASE("Vector name of a net below the top", kTable) {
  for (const bool compat : {true, false}) {
    CAPTURE(compat);
    SchemSession s;
    s.project().compat.xschem_compat = compat;
    const auto input = tsim::kGolden / "SCHEM-SIM-03/input";
    for (const char* name : {"tb.sch", "stage.sch", "stage.sym"}) s.folder().write(name, read_file(input / name));
    tsim::copy_devices(s.folder().path(), {"ipin.sym", "opin.sym", "res.sym", "lab_pin.sym"});
    REQUIRE(s.schematic({"open", s.folder().str("tb.sch")}).ok());
    CHECK(s.schematic({"vector", "MID", "-path", ".x1."}).value.to_string() == "x1.mid");
    CHECK(s.schematic({"vector", "OUT"}).value.to_string() == "out");  // the current path: the top
    CHECK(s.schematic({"vector", "OUT", "-path", "."}).value.to_string() == "out");
    REQUIRE(s.schematic({"descend", "x1"}).ok());
    CHECK(s.schematic({"vector", "MID"}).value.to_string() == "x1.mid");  // the current path: .x1.
    CHECK(s.schematic({"vector", "A"}).value.to_string() == "in");
    const std::string usage = "Usage: schematic vector <net> [-path <hierarchy path>]";
    CHECK(SchemSession::message(s.schematic({"vector"})) == usage);
    CHECK(SchemSession::message(s.schematic({"vector", "MID", "-path", "x1"})) == usage);
    CHECK(SchemSession::message(s.schematic({"vector", "MID", "-path", ".x1..x2."})) == usage);
  }
}

// Review of PR #150: a `-path` the session has not descended along is walked
// through the instances (rule 2 of "Simulator vector names" resolves the port
// A of x1 to the top net IN) without opening the child schematic; a path
// that names no instance is only prefixed. Both modes.
TEST_CASE("schematic vector -path resolves ports without descending", kTable) {
  for (const bool compat : {true, false}) {
    CAPTURE(compat);
    SchemSession s;
    s.project().compat.xschem_compat = compat;
    const auto input = tsim::kGolden / "SCHEM-SIM-03/input";
    for (const char* name : {"tb.sch", "stage.sch", "stage.sym"}) s.folder().write(name, read_file(input / name));
    tsim::copy_devices(s.folder().path(), {"ipin.sym", "opin.sym", "res.sym", "lab_pin.sym"});
    REQUIRE(s.schematic({"open", s.folder().str("tb.sch")}).ok());
    const std::size_t open = s.schem().documents.size();
    CHECK(s.schematic({"vector", "A", "-path", ".x1."}).value.to_string() == "in");
    CHECK(s.schematic({"vector", "Y", "-path", ".x1."}).value.to_string() == "out");
    CHECK(s.schematic({"vector", "MID", "-path", ".x1."}).value.to_string() == "x1.mid");
    CHECK(s.schematic({"vector", "A", "-path", ".x9."}).value.to_string() == "x9.a");
    CHECK(s.schem().documents.size() == open);
    REQUIRE(s.schematic({"descend", "x1"}).ok());
    CHECK(s.schematic({"vector", "A", "-path", ".x1."}).value.to_string() == "in");
  }
}
