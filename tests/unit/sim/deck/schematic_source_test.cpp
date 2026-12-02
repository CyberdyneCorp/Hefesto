// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `schematic <file>` circuit source (M9 R5, task 16.1; capability
// schematic-simulation-integration "Schematic circuit source", capability
// simulation-netlist-preparation "Circuit sources"): sim::prepare netlists
// the schematic in memory (schem::build_deck), then treats the deck as a raw
// deck; `sim dut schematic <file>` followed by `sim run` reaches the job
// manager (the fake engine of the `sim` command tests, in-memory files).
// The IHP scenario is in tests/unit/schem/sim/simulate_test.cpp.
//
// Owner: SCHEMSIM.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "../cmd/sim_fixture.hpp"
#include "hefesto/compat/compat_settings.hpp"
#include "hefesto/sim/deck/deck.hpp"
#include "sim/deck/schematic_source.hpp"

namespace sim = hefesto::sim;
using hefesto::test::simcmd::Console;

#define SOURCE "[cap:schematic-simulation-integration][req:Schematic circuit source]"
#define CIRCUIT "[cap:simulation-netlist-preparation][req:Circuit sources]"

namespace {

constexpr const char* kHeader = "v {xschem version=3.4.8RC file_version=1.3}\nG {}\nK {}\nV {}\nS {}\nE {}\n";

const std::filesystem::path kDevices =
    std::filesystem::path{HEFESTO_SOURCE_DIR} / "assets/schematic/xschem_library/devices";

std::string read_file(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  std::ostringstream text;
  text << in.rdbuf();
  return text.str();
}

// The system symbols `names` copied into the in-memory folder `w/`.
void copy_devices(Console& c, std::initializer_list<const char*> names) {
  for (const char* name : names) c.file(std::string{"/w/"} + name, read_file(kDevices / name));
}

// A resistor testbench whose code block is `code`, at `w/tb.sch`.
void testbench(Console& c, const std::string& code) {
  copy_devices(c, {"res.sym", "lab_pin.sym", "gnd.sym", "code.sym"});
  c.file("/w/tb.sch", std::string{kHeader} +
                         "C {res.sym} 0 0 0 0 {name=R1 value=1k}\n"
                         "C {lab_pin.sym} 0 -30 0 0 {name=l1 lab=in}\n"
                         "C {gnd.sym} 0 30 0 0 {name=l2 lab=GND}\n"
                         "C {code.sym} 100 0 0 0 {name=s1 only_toplevel=false value=\"" +
                         code + "\"}\n");
}

// An nfet testbench whose gate `G` is driven only by a source of its code
// block (the net driver check reports `undriven node: G`); with `shorted`,
// a wire also joins the labels `A` and `B`.
void undriven_testbench(Console& c, bool shorted) {
  copy_devices(c, {"lab_pin.sym", "gnd.sym", "code.sym"});
  c.file("/w/nfet.sym", std::string{kHeader} +
                           "K {type=nmos format=\"@name @pinlist nfet\" template=\"name=M1\"}\n"
                           "B 5 17.5 -32.5 22.5 -27.5 {name=D dir=inout}\n"
                           "B 5 -22.5 -2.5 -17.5 2.5 {name=G dir=in}\n"
                           "B 5 17.5 27.5 22.5 32.5 {name=S dir=inout}\n");
  std::string text = std::string{kHeader} +
                     "C {nfet.sym} 100 100 0 0 {name=M1}\n"
                     "C {lab_pin.sym} 80 100 0 0 {name=l1 lab=G}\n"
                     "C {lab_pin.sym} 120 70 0 0 {name=l2 lab=D}\n"
                     "C {gnd.sym} 120 130 0 0 {name=l3 lab=0}\n"
                     "C {code.sym} 300 0 0 0 {name=s1 only_toplevel=false value=\"vg G 0 1\nvd D 0 1\n.op\"}\n";
  if (shorted) {
    text += "N 500 0 600 0 {}\nC {lab_pin.sym} 500 0 0 0 {name=l4 lab=A}\nC {lab_pin.sym} 600 0 0 0 {name=l5 lab=B}\n";
  }
  c.file("/w/tb.sch", text);
}

sim::Testbench schematic_testbench(const std::string& file) {
  sim::Testbench tb;
  tb.name = "tb";
  tb.dut = sim::CircuitSource{sim::CircuitSource::Kind::schematic, file, sim::ParasiticMode::none};
  return tb;
}

hefesto::diag::Outcome<sim::PreparedDeck> prepare(Console& c, const std::string& file = "/w/tb.sch") {
  sim::DeckContext context;
  context.files = &c.services.files();
  context.editor = &c.editor;
  return sim::prepare(schematic_testbench(file), context);
}

bool has_code(const std::vector<hefesto::diag::Diagnostic>& ds, std::string_view code) {
  return std::any_of(ds.begin(), ds.end(), [&](const auto& d) { return d.code == code; });
}

}  // namespace

// "Deck handed to validation": the deck is the testbench's hier netlist
// (title line `** sch_path: ...`, its elements, the code block), validated
// and sanitised as a raw deck; a refusal fails with its diagnostic.
TEST_CASE("Deck handed to validation", SOURCE CIRCUIT) {
  Console c;
  testbench(c, "V1 in 0 1\n.op\n.control\nop\nwrite tb.raw\nquit\n.endc");
  const auto deck = prepare(c);
  INFO((deck.ok() ? std::string{} : deck.error().code + " " + deck.error().text));
  REQUIRE(deck.ok());
  const std::vector<std::string>& lines = deck.value().lines;
  REQUIRE_FALSE(lines.empty());
  CHECK(lines.front().starts_with("** sch_path: "));
  CHECK(std::find(lines.begin(), lines.end(), "R1 in GND 1k") != lines.end());
  CHECK(std::find(lines.begin(), lines.end(), ".op") != lines.end());
  // The control block is kept (allowed for a schematic source), translated.
  CHECK(std::find(lines.begin(), lines.end(), "echo hefesto-capture 0") != lines.end());
  CHECK(std::find(lines.begin(), lines.end(), "quit") == lines.end());
  CHECK(lines.back() == ".end");
  CHECK(deck.value().sha256.size() == 64);
  CHECK(deck.value().names.empty());
  CHECK_FALSE(has_code(deck.value().diagnostics, "SIM-DECK-005"));

  Console refused;
  testbench(refused, "V1 in 0 1");
  const auto none = prepare(refused);
  REQUIRE_FALSE(none.ok());
  CHECK(none.error().code == "SIM-DECK-008");
}

// The open document is the one simulated, with its unsaved edits; a file
// that cannot be read builds nothing.
TEST_CASE("the schematic source reads the open document, else the file", SOURCE) {
  Console c;
  const auto missing = prepare(c, "/w/missing.sch");
  REQUIRE_FALSE(missing.ok());
  CHECK(missing.error().code == "SIM-DECK-001");
  sim::DeckContext context;  // no editor
  context.files = &c.services.files();
  const auto no_editor = sim::prepare(schematic_testbench("/w/tb.sch"), context);
  REQUIRE_FALSE(no_editor.ok());
  CHECK(no_editor.error().code == "SIM-DECK-013");
}

// Q-SCHEM-53 (approved 2026-11-27, both modes): a netlist that fails only by
// the driver check still gives the deck, with the findings as warnings.
TEST_CASE("Undriven node does not block the deck", SOURCE) {
  for (const bool compat : {true, false}) {
    CAPTURE(compat);
    Console c;
    hefesto::compat::CompatSettings settings;
    settings.xschem_compat = compat;
    c.editor.schem.compat = &settings;
    undriven_testbench(c, false);
    const auto deck = prepare(c);
    INFO((deck.ok() ? std::string{} : deck.error().code + " " + deck.error().text));
    REQUIRE(deck.ok());
    const auto& lines = deck.value().lines;
    CHECK(std::find(lines.begin(), lines.end(), "M1 D G 0 nfet") != lines.end());
    CHECK(has_code(deck.value().diagnostics, "SCHEM-NET-019"));
    CHECK_FALSE(has_code(deck.value().diagnostics, "SCHEM-SIM-004"));
    c.editor.schem.compat = nullptr;
  }
}

TEST_CASE("Short together with an undriven node blocks the deck", SOURCE) {
  for (const bool compat : {true, false}) {
    CAPTURE(compat);
    Console c;
    hefesto::compat::CompatSettings settings;
    settings.xschem_compat = compat;
    c.editor.schem.compat = &settings;
    undriven_testbench(c, true);
    const auto deck = prepare(c);
    REQUIRE_FALSE(deck.ok());
    CHECK(deck.error().code == "SCHEM-SIM-004");
    c.editor.schem.compat = nullptr;
  }
}

// `sim dut schematic <file>` followed by a run reaches the job manager.
TEST_CASE("sim dut schematic runs through the job manager", SOURCE CIRCUIT) {
  Console c;
  testbench(c, "V1 in 0 1\n.op");
  c.ok({"testbench", "new", "tb"});
  c.ok({"dut", "schematic", "/w/tb.sch"});
  const std::string id = c.ok({"run", "-wait"});
  const sim::JobRecord* rec = c.editor.sim.jobs.record(id);
  REQUIRE(rec != nullptr);
  CHECK(rec->job.state == sim::JobState::completed);
  CHECK(c.host.loads == 1);
  const std::string deck = c.read("sim/" + id + "/deck.spice");
  CHECK(deck.find("\nR1 in GND 1k\n") != std::string::npos);
}

// Fix pass (review of PR #155): `sim dut schematic` netlists in the
// session's environment, as `schematic deck` (and so `schematic simulate`)
// does: a `tcleval` value is evaluated in the sandboxed interpreter, where
// the source's bare environment wrote `?`.
TEST_CASE("the schematic source netlists tcleval values like schematic deck", SOURCE) {
  Console c;
  copy_devices(c, {"lab_pin.sym", "gnd.sym", "code.sym"});
  c.file("/w/r.sym",
         std::string{kHeader} + "K {type=resistor\nformat=\"@name @pinlist @value\"\ntemplate=\"name=R1 value=1k\"}\n"
                                "B 5 -2.5 -32.5 2.5 -27.5 {name=P dir=inout}\nB 5 -2.5 27.5 2.5 32.5 {name=M dir=inout}\n");
  c.file("/w/tb.sch", std::string{kHeader} +
                          "C {r.sym} 0 0 0 0 {name=R1 value=\"tcleval(A=[ev7 \\{ 2e-6 * 5e-6 \\} ])\"}\n"
                          "C {lab_pin.sym} 0 -30 0 0 {name=l1 lab=in}\n"
                          "C {gnd.sym} 0 30 0 0 {name=l2 lab=GND}\n"
                          "C {code.sym} 100 0 0 0 {name=s1 only_toplevel=false value=\"V1 in 0 1\n.op\"}\n");
  c.ok({"testbench", "new", "tb"});
  c.ok({"dut", "schematic", "/w/tb.sch"});
  const std::string deck = c.ok({"deck"});
  INFO(deck);
  CHECK(deck.find("R1 in GND A=1e-11") != std::string::npos);
  REQUIRE(c.run("schematic", {"open", "/w/tb.sch"}).ok());
  const auto schematic = c.run("schematic", {"deck"});
  REQUIRE(schematic.ok());
  CHECK(schematic.value.to_string().find("R1 in GND A=1e-11") != std::string::npos);
}

// M9 R7 (task 16.2; R5 open item): the deck's capture points reach the
// prepared deck (PreparedDeck::captures), indexed as the `echo
// hefesto-capture <n>` lines of the translated `.control` block; they were
// dropped, so the job runner could not tell what `write` captured.
TEST_CASE("Raw file write captured: the capture points reach the prepared deck",
          "[cap:schematic-simulation-integration][req:Control block translation]") {
  Console c;
  testbench(c, "V1 in 0 1\n.op\n.control\nsave all\nop\nwrite tb.raw\nset appendwrite\ndc V1 0 1 0.5\n"
               "write tb.raw v(in)\nwrdata tb.txt v(in)\n.endc");
  const auto deck = prepare(c);
  INFO((deck.ok() ? std::string{} : deck.error().code + " " + deck.error().text));
  REQUIRE(deck.ok());
  const std::vector<hefesto::schem::DeckCapture> expected{
      {"tb.raw", {}, false, false}, {"tb.raw", {"v(in)"}, false, true}, {"tb.txt", {"v(in)"}, true, true}};
  CHECK(deck.value().captures == expected);
  const std::vector<std::string>& lines = deck.value().lines;
  for (std::size_t n = 0; n < expected.size(); ++n) {
    CHECK(std::find(lines.begin(), lines.end(), "echo hefesto-capture " + std::to_string(n)) != lines.end());
  }

  // A raw deck has none.
  sim::Testbench raw;
  raw.name = "raw";
  raw.dut = sim::CircuitSource{sim::CircuitSource::Kind::raw, {}, sim::ParasiticMode::none};
  raw.lines = {"* raw", "V1 a 0 1", "R1 a 0 1k", ".op", ".end"};
  sim::DeckContext context;
  context.files = &c.services.files();
  const auto plain = sim::prepare(raw, context);
  REQUIRE(plain.ok());
  CHECK(plain.value().captures.empty());
}

// M9 R7 integration (R7-SIMCORE-2): `schematic simulate` calls
// prepare_schematic_deck directly, not through sim::prepare's schematic
// source; its deck's unresolved file references are commented out too.
TEST_CASE("prepare_schematic_deck comments out unresolved file references",
          "[cap:simulation-netlist-preparation][req:Model library resolution]") {
  Console c;
  hefesto::schem::Deck deck;
  deck.text = "** sch_path: /w/tb.sch\n.include tb.save\nR1 a 0 1\n.control\nop\n.endc\n.end\n";
  deck.control = true;
  sim::DeckContext context;
  context.files = &c.services.files();
  context.editor = &c.editor;
  const auto prepared = sim::prepare_schematic_deck(schematic_testbench("/w/tb.sch"), deck, context);
  INFO((prepared.ok() ? std::string{} : prepared.error().code + " " + prepared.error().text));
  REQUIRE(prepared.ok());
  const std::vector<std::string>& lines = prepared.value().lines;
  CHECK(std::find(lines.begin(), lines.end(), "* hefesto unresolved: .include tb.save") != lines.end());
  CHECK(has_code(prepared.value().diagnostics, "SIM-DECK-024"));
}
