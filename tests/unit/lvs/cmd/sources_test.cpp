// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The layout and schematic sources of `lvs` (M9 R5; lvs-command "Layout
// netlist from extraction" with its scenarios "One-step LVS on iPad" at the
// core level, "Rerun after editing one cell", "Extract style changed" and
// "User settings untouched"; "Cross-probing"; design D4, D16; Q-LVS-32,
// Q-LVS-33 (a)). Every layout is Hefesto-authored on the EXTRACT cases'
// exttest technology, in memory, with no external process.
//
// Owner: LVSCMD; written by MAPS in M9 R5 (LVS implementation team, no
// netgen reader).

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "../../extract/command/run_fixture.hpp"
#include "hefesto/cell/host.hpp"
#include "hefesto/lvs/cmd/codes.hpp"
#include "hefesto/lvs/cmd/commands.hpp"
#include "hefesto/netlist/name_map.hpp"
#include "hefesto/netlist/spice/spice.hpp"
#include "hefesto/schem/file/save.hpp"
#include "hefesto/schem/lib/symbol_cache.hpp"
#include "hefesto/schem/net/netlist.hpp"

namespace {

namespace lvs = hefesto::lvs;
namespace platform = hefesto::platform;
namespace spice = hefesto::netlist::spice;
using extcmd_test::mag;
using extcmd_test::Session;
using extcmd_test::use;

// An nfet with labelled source, drain and gate (EX-026's layout).
const std::string kFet = mag(
    "<< nfet >>\nrect 0 0 2 4\n<< ndiff >>\nrect -3 0 0 4\nrect 2 0 5 4\n<< poly >>\nrect 0 -2 2 0\nrect 0 4 2 6\n"
    "<< labels >>\nrlabel ndiff -2 2 -2 2 0 s\nrlabel ndiff 3 2 3 2 0 d\nrlabel poly 1 5 1 5 0 g\n");

// exttest.tech with a second extract style, `other` (the same rules).
std::string two_style_tech() {
  std::string tech = extcmd_test::case_input("EX-026", "exttest.tech");
  const std::string head = "extract\nstyle exttest\n";
  const auto start = tech.find(head);
  REQUIRE(start != std::string::npos);
  const auto end = tech.find("\nend\n", start);
  REQUIRE(end != std::string::npos);
  tech.insert(end, "\nstyle other\n" + tech.substr(start + head.size(), end - start - head.size()));
  return tech;
}

// The `lvs` preset netlist of `cell` as the schematic side: the comparison
// matches when the layout has not changed since.
void schematic_from_layout(Session& s, const std::string& cell, const std::string& name) {
  hefesto::extract::RunRequest base;
  base.loader = s.loader();
  const auto rendered = lvs::layout_circuit(s.editor, s.files(), cell, s.editor.netlist.spice, base);
  INFO((rendered.ok() ? std::string{} : rendered.error().text));
  REQUIRE(rendered.ok());
  REQUIRE(rendered.value().source.bytes.has_value());
  s.file(name, *rendered.value().source.bytes);
}

std::string lvs_line(const std::string& cell, const std::string& schematic) {
  return "lvs -layout " + cell + " /w/" + schematic + " /w/setup.tcl /w/comp.out";
}

const lvs::LvsResult& last(Session& s, const std::string& document) {
  const auto it = s.editor.lvs.last_results.find(document);
  REQUIRE(it != s.editor.lvs.last_results.end());
  return it->second;
}

}  // namespace

TEST_CASE("lvs -layout extracts, netlists and compares in process (One-step LVS on iPad, core)",
          "[cap:lvs-command][req:Layout netlist from extraction]") {
  for (const bool magic_compat : {true, false}) {
    Session s{magic_compat};
    s.file("setup.tcl", "# no commands\n");
    s.load("fet", kFet);
    schematic_from_layout(s, "fet", "fet_sch.spice");
    s.file("fet.ext", "");  // stale: the run must extract it again
    REQUIRE(s.run(lvs_line("fet", "fet_sch.spice")).ok());
    CHECK(s.editor.lvs.headless_status == 0);
    CHECK(last(s, "fet").clean);
    CHECK(s.read("fet.ext").starts_with("timestamp "));
    CHECK(s.editor.lvs.layout_cells.at("fet") == std::set<std::string, std::less<>>{"fet"});
    REQUIRE(s.editor.lvs.names1 != nullptr);
    CHECK(s.editor.lvs.names2 == nullptr);  // a netlist file has no map
    const auto* gate = s.editor.lvs.names1->find_net("g");
    REQUIRE(gate != nullptr);
    REQUIRE(gate->layout() != nullptr);
    CHECK(gate->layout()->type == "p");  // the .ext record's layer name
  }
}

TEST_CASE("lvs -layout attaches layout references to a mismatching result",
          "[cap:lvs-command][req:Cross-probing]") {
  Session s;
  s.file("setup.tcl", "# no commands\n");
  s.load("fet", kFet);
  schematic_from_layout(s, "fet", "fet_sch.spice");
  std::string schematic = s.read("fet_sch.spice");
  // The device's source on its drain net: a different topology.
  const auto device = schematic.find("\nM");
  REQUIRE(device != std::string::npos);
  const auto source = schematic.find(" s ", device);
  REQUIRE(source != std::string::npos);
  schematic.replace(source, 3, " d ");
  s.file("fet_sch.spice", schematic);
  REQUIRE(s.run(lvs_line("fet", "fet_sch.spice")).ok());
  CHECK(s.editor.lvs.headless_status == 1);
  const lvs::LvsResult result = last(s, "fet");  // a copy: GCC 13 -Wdangling-reference
  CHECK_FALSE(result.clean);
  bool layout_ref = false;
  for (const auto& report : result.reports) {
    for (const auto& ref : report.references) {
      layout_ref = layout_ref || (ref.source == lvs::ObjectReference::Source::layout && ref.circuit == 1);
    }
  }
  CHECK(layout_ref);
}

TEST_CASE("lvs -layout re-extracts only the edited cell and its parents (Rerun after editing one cell)",
          "[cap:lvs-command][req:Layout netlist from extraction]") {
  Session s;
  // In memory, cell files count as writable (the local host would mark the
  // subcells read-only, and `pad` could not be edited).
  s.editor.cell_session.host = hefesto::cell::make_memory_file_host(s.files(), "/w");
  s.file("setup.tcl", "# no commands\n");
  s.file("fet.mag", kFet);
  s.file("pad.mag", mag("<< metal1 >>\nrect 0 0 4 4\n<< labels >>\nrlabel metal1 1 1 1 1 0 p\n"));
  s.load("top", mag(use("fet", "f0") + use("pad", "p0", 20, 0)));
  schematic_from_layout(s, "top", "top_sch.spice");
  REQUIRE(s.run(lvs_line("top", "top_sch.spice")).ok());
  CHECK(last(s, "top").clean);
  // A blank line at the end of a .ext survives only if the file is not
  // written again.
  for (const std::string cell : {"fet", "pad", "top"}) {
    s.file(cell + ".ext", s.read(cell + ".ext") + "\n");
  }
  REQUIRE(s.run("load pad").ok());
  REQUIRE(s.run("box 0 0 4 4").ok());
  REQUIRE(s.run("paint metal1").ok());  // an edit that changes no connectivity
  REQUIRE(s.run("load top").ok());
  REQUIRE(s.run(lvs_line("top", "top_sch.spice")).ok());
  CHECK(last(s, "top").clean);
  CHECK(s.read("fet.ext").ends_with("\n\n"));
  CHECK_FALSE(s.read("pad.ext").ends_with("\n\n"));
  CHECK_FALSE(s.read("top.ext").ends_with("\n\n"));
  CHECK(s.editor.lvs.layout_cells.at("top") == std::set<std::string, std::less<>>{"fet", "pad", "top"});
}

TEST_CASE("lvs -layout re-extracts every cell after the extract style changed (Extract style changed)",
          "[cap:lvs-command][req:Layout netlist from extraction]") {
  Session s{true, true, "/w", two_style_tech()};
  s.file("setup.tcl", "# no commands\n");
  s.file("fet.mag", kFet);
  s.load("top", mag(use("fet", "f0")));
  schematic_from_layout(s, "top", "top_sch.spice");
  REQUIRE(s.run(lvs_line("top", "top_sch.spice")).ok());
  CHECK(last(s, "top").clean);
  REQUIRE(s.read("fet.ext").find("\nstyle exttest\n") != std::string::npos);
  REQUIRE(s.run("extract style other").ok());
  REQUIRE(s.run(lvs_line("top", "top_sch.spice")).ok());
  CHECK(last(s, "top").clean);
  CHECK(s.read("fet.ext").find("\nstyle other\n") != std::string::npos);
  CHECK(s.read("top.ext").find("\nstyle other\n") != std::string::npos);
}

TEST_CASE("lvs -layout leaves the user's ext2spice settings unchanged (User settings untouched)",
          "[cap:lvs-command][req:Layout netlist from extraction]") {
  Session s;
  s.file("setup.tcl", "# no commands\n");
  s.load("fet", kFet);
  schematic_from_layout(s, "fet", "fet_sch.spice");
  REQUIRE(s.run("ext2spice format hspice").ok());
  REQUIRE(s.run("ext2spice cthresh 0").ok());
  const spice::SpiceSettings before = s.editor.netlist.spice;
  REQUIRE(s.run(lvs_line("fet", "fet_sch.spice")).ok());
  CHECK(last(s, "fet").clean);
  CHECK(s.editor.netlist.spice == before);
  CHECK(s.editor.netlist.spice.format == spice::Dialect::hspice);
}

TEST_CASE("lvs -layout fails as an input error for a cell that is not loaded",
          "[cap:lvs-command][req:Headless LVS]") {
  Session s;
  s.file("setup.tcl", "# no commands\n");
  s.file("x.spice", "* empty\n");
  const auto r = s.run(lvs_line("nosuch", "x.spice"));
  CHECK_FALSE(r.ok());
  CHECK(s.editor.lvs.headless_status == 2);
}

TEST_CASE("lvs netlists a .sch side in memory in LVS mode", "[cap:lvs-command][req:Layout netlist from extraction]") {
  Session s;
  s.file("setup.tcl", "# no commands\n");
  platform::LocalFileSystem local;
  const platform::Path devices = platform::Path{HEFESTO_SOURCE_DIR} / "tests/data/schem/net/devices";
  for (const std::string name : {"res.sym", "lab_pin.sym"}) {
    auto text = local.read(devices / name);
    REQUIRE(text.ok());
    s.file(name, text.value());
  }
  // Not `r`: a subcircuit named r would shadow the resistor class, as in netgen.
  s.file("rdiv.sch",
         "v {xschem version=3.4.8RC file_version=1.3}\nG {}\nK {}\nV {}\nS {}\nE {}\n"
         "C {res.sym} 0 0 0 0 {name=R1 value=1k}\n"
         "C {lab_pin.sym} 0 -30 0 0 {name=l1 lab=a}\n"
         "C {lab_pin.sym} 0 30 0 0 {name=l2 lab=b}\n");
  s.editor.schem.search_path = hefesto::schem::SearchPath{std::vector<platform::Path>{platform::Path{"/w"}}};
  // The same text as a SPICE file on the other side.
  const auto circuit = lvs::schematic_circuit(s.editor, s.files(), "/w/rdiv.sch", s.project.compat);
  REQUIRE(circuit.ok());
  REQUIRE(circuit.value().source.bytes.has_value());
  CHECK(circuit.value().source.bytes->find("R1 a b 1k") != std::string::npos);
  REQUIRE(circuit.value().names != nullptr);
  const auto* r1 = circuit.value().names->find_device("R1");
  REQUIRE(r1 != nullptr);
  REQUIRE(r1->instance() != nullptr);
  CHECK(r1->instance()->object == hefesto::schem::ObjectRef{hefesto::schem::ObjectKind::instance, 0});
  s.file("rdiv.spice", *circuit.value().source.bytes);
  REQUIRE(s.run("lvs /w/rdiv.spice /w/rdiv.sch /w/setup.tcl /w/comp.out").ok());
  INFO(*circuit.value().source.bytes);
  CHECK(s.editor.lvs.headless_status == 0);
  CHECK(s.editor.lvs.names2 != nullptr);
  CHECK(s.editor.lvs.names1 == nullptr);
}

// M9 R9 integration (open item carried from round 7): the `.sch` side is
// netlisted with option lvs_ignore on, so an instance marked lvs_ignore=true
// is left out of the compared netlist (before the fix it was written).
TEST_CASE("an LVS .sch side leaves out lvs_ignore instances",
          "[cap:schematic-simulation-integration][req:Schematic to layout cross-probing]") {
  Session s;
  platform::LocalFileSystem local;
  const platform::Path devices = platform::Path{HEFESTO_SOURCE_DIR} / "tests/data/schem/net/devices";
  for (const std::string name : {"res.sym", "lab_pin.sym"}) {
    auto text = local.read(devices / name);
    REQUIRE(text.ok());
    s.file(name, text.value());
  }
  s.file("rign.sch",
         "v {xschem version=3.4.8RC file_version=1.3}\nG {}\nK {}\nV {}\nS {}\nE {}\n"
         "C {res.sym} 0 0 0 0 {name=R1 value=1k}\n"
         "C {res.sym} 100 0 0 0 {name=R2 value=2k lvs_ignore=true}\n"
         "C {lab_pin.sym} 0 -30 0 0 {name=l1 lab=a}\n"
         "C {lab_pin.sym} 0 30 0 0 {name=l2 lab=b}\n");
  s.editor.schem.search_path = hefesto::schem::SearchPath{std::vector<platform::Path>{platform::Path{"/w"}}};
  const auto circuit = lvs::schematic_circuit(s.editor, s.files(), "/w/rign.sch", s.project.compat);
  REQUIRE(circuit.ok());
  REQUIRE(circuit.value().source.bytes.has_value());
  INFO(*circuit.value().source.bytes);
  CHECK(circuit.value().source.bytes->find("R1 a b 1k") != std::string::npos);
  CHECK(circuit.value().source.bytes->find("R2") == std::string::npos);
}

// M9 R10 (round-9 open item): a `.sch` side whose symbols are not found
// (a Magic-mode run without `schematic pdk <variant>`) is no longer
// netlisted as an empty cell without a word: LVS-CMD-012 names the
// missing symbols and the run goes on. Fails without the fix (no warning).
TEST_CASE("an LVS .sch side with missing symbols warns with LVS-CMD-012",
          "[cap:lvs-command][req:Layout netlist from extraction]") {
  for (const bool compat : {true, false}) {
    Session s;
    s.project.compat.netgen_compat = compat;
    platform::LocalFileSystem local;
    const platform::Path devices = platform::Path{HEFESTO_SOURCE_DIR} / "tests/data/schem/net/devices";
    auto pin = local.read(devices / "lab_pin.sym");
    REQUIRE(pin.ok());
    s.file("lab_pin.sym", pin.value());
    s.file("rmiss.sch",
           "v {xschem version=3.4.8RC file_version=1.3}\nG {}\nK {}\nV {}\nS {}\nE {}\n"
           "C {sky130_fd_pr/nfet_01v8.sym} 0 0 0 0 {name=M1 L=0.15 W=1}\n"
           "C {lab_pin.sym} 0 -30 0 0 {name=l1 lab=a}\n");
    s.editor.schem.search_path = hefesto::schem::SearchPath{std::vector<platform::Path>{platform::Path{"/w"}}};
    const auto circuit = lvs::schematic_circuit(s.editor, s.files(), "/w/rmiss.sch", s.project.compat);
    REQUIRE(circuit.ok());
    REQUIRE(circuit.value().warnings.size() == 1);
    const auto& warning = circuit.value().warnings.front();
    CHECK(warning.code == lvs::cmd_codes::kMissingSymbols);
    INFO(warning.text);
    CHECK(warning.text.find("1 symbol was not found (sky130_fd_pr/nfet_01v8.sym)") != std::string::npos);
  }
}

// Fix pass (review of PR #155): with the session's environment
// (schem::session_environment, as `lvs` passes it), a `.sch` side is the
// netlist `schematic netlist -lvs` gives: `tcleval` values are evaluated in
// the sandboxed interpreter; the bare environment writes `?`.
TEST_CASE("an LVS .sch side netlists tcleval values in the session's environment",
          "[cap:lvs-command][req:Layout netlist from extraction]") {
  Session s;
  s.file("r.sym",
         "v {xschem version=3.4.8RC file_version=1.3}\nG {}\n"
         "K {type=resistor\nformat=\"@name @pinlist @value\"\ntemplate=\"name=R1 value=1k\"}\nV {}\nS {}\nE {}\n"
         "B 5 -2.5 -32.5 2.5 -27.5 {name=P dir=inout}\nB 5 -2.5 27.5 2.5 32.5 {name=M dir=inout}\n");
  s.file("rt.sch", "v {xschem version=3.4.8RC file_version=1.3}\nG {}\nK {}\nV {}\nS {}\nE {}\n"
                   "C {r.sym} 0 0 0 0 {name=R1 value=\"tcleval(A=[ev7 \\{ 2e-6 * 5e-6 \\} ])\"}\n");
  s.editor.schem.search_path = hefesto::schem::SearchPath{std::vector<platform::Path>{platform::Path{"/w"}}};
  const auto bare = lvs::schematic_circuit(s.editor, s.files(), "/w/rt.sch", s.project.compat);
  REQUIRE(bare.ok());
  CHECK(bare.value().source.bytes->find("R1 ") != std::string::npos);
  CHECK(bare.value().source.bytes->find("A=1e-11") == std::string::npos);
  const auto session = lvs::schematic_circuit(s.editor, s.files(), "/w/rt.sch", s.project.compat,
                                              hefesto::schem::session_environment(s.context(), s.editor.schem));
  REQUIRE(session.ok());
  INFO(*session.value().source.bytes);
  CHECK(session.value().source.bytes->find(" A=1e-11") != std::string::npos);
}
