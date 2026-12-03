// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M9 R9 (openspec/changes/m9-lvs-simulation task 16.3; SCHEM workstream,
// M8 implementation team, xschem clean room, no netgen reader):
// `schematic lvs` runs `lvs -layout <cell> <document.sch>` through the
// command registry, and its cross-probe forms map schematic objects to
// their layout partners and back (schem/lvs/schematic_lvs.hpp). Layouts
// are Hefesto-authored on the EXTRACT cases' exttest technology, in memory.
//
// Owner: SCHEM (M9 R9).

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <string>
#include <vector>

#include "../../extract/command/run_fixture.hpp"
#include "hefesto/lvs/cmd/commands.hpp"
#include "hefesto/schem/lvs/schematic_lvs.hpp"

namespace {

namespace schem = hefesto::schem;
namespace lvs = hefesto::lvs;
namespace platform = hefesto::platform;
using extcmd_test::mag;
using extcmd_test::Session;

#define LVS_SCH "[cap:schematic-simulation-integration][req:Schematic-driven LVS command]"
#define XPROBE "[cap:schematic-simulation-integration][req:Schematic to layout cross-probing]"

// An nfet whose source, drain and gate are ports (EX-026's layout).
const std::string kFet = mag(
    "<< nfet >>\nrect 0 0 2 4\n<< ndiff >>\nrect -3 0 0 4\nrect 2 0 5 4\n<< poly >>\nrect 0 -2 2 0\nrect 0 4 2 6\n"
    "<< labels >>\nrlabel ndiff -2 2 -2 2 0 s\nport 3 nsew\nrlabel ndiff 3 2 3 2 0 d\nport 1 nsew\n"
    "rlabel poly 1 5 1 5 0 g\nport 2 nsew\n");

// A four-pin nfet symbol that netlists as the layout's device line.
const std::string kNfetSymbol =
    "v {xschem version=3.4.8RC file_version=1.3}\nG {}\n"
    "K {type=nmos\nformat=\"@spiceprefix@name @pinlist @model w=40n l=20n\"\n"
    "template=\"name=M1 model=nfet spiceprefix=\"}\nV {}\nS {}\nE {}\n"
    "B 5 17.5 -32.5 22.5 -27.5 {name=d dir=inout}\nB 5 -22.5 -2.5 -17.5 2.5 {name=g dir=in}\n"
    "B 5 17.5 27.5 22.5 32.5 {name=s dir=inout}\nB 5 17.5 -2.5 22.5 2.5 {name=b dir=in}\n";

const std::string kHeader = "v {xschem version=3.4.8RC file_version=1.3}\nG {}\nK {}\nV {}\nS {}\nE {}\n";

// The schematic of the layout: instance 0 is the transistor; the ports
// d, g, s and the bulk port GND (instances 1-4) sit on its pins. `drain` and
// `source` name the nets of its d and s pins.
std::string fet_schematic(const std::string& drain = "d", const std::string& source = "s") {
  return kHeader + "C {nfet4.sym} 0 0 0 0 {name=M1 model=nfet}\n" + "C {iopin.sym} 20 -30 0 0 {name=p1 lab=" +
         drain + "}\n" + "C {ipin.sym} -20 0 0 0 {name=p2 lab=g}\n" + "C {iopin.sym} 20 30 0 0 {name=p3 lab=" +
         source + "}\n" + "C {iopin.sym} 20 0 0 0 {name=p4 lab=GND}\n";
}

// A session with layout `fet` loaded and `fet.sch` beside it, opened.
struct LvsRun {
  Session s;

  explicit LvsRun(const std::string& schematic = fet_schematic(), bool netgen_compat = true) {
    s.project.compat.netgen_compat = netgen_compat;
    s.file("setup.tcl", "# no commands\n");
    platform::LocalFileSystem local;
    const platform::Path devices = platform::Path{HEFESTO_SOURCE_DIR} / "tests/data/schem/net/devices";
    for (const std::string name : {"ipin.sym", "iopin.sym", "lab_pin.sym"}) {
      auto text = local.read(devices / name);
      REQUIRE(text.ok());
      s.file(name, text.value());
    }
    s.file("nfet4.sym", kNfetSymbol);
    s.file("fet.sch", schematic);
    s.load("fet", kFet);
    s.editor.schem.search_path = schem::SearchPath{std::vector<platform::Path>{platform::Path{"/w"}}};
    REQUIRE(run("schematic open /w/fet.sch").ok());
  }

  hefesto::cmd::CommandResult run(const std::string& line) {
    auto result = s.run(line);
    if (!result.ok()) {
      UNSCOPED_INFO(line << ": " << (result.diagnostics.empty() ? std::string{} : result.diagnostics.front().text));
    }
    return result;
  }

  // The printed texts since the last call.
  std::string printed() { return s.take_printed(); }

  lvs::LvsResult last() {
    const auto it = s.editor.lvs.last_results.find("fet");
    REQUIRE(it != s.editor.lvs.last_results.end());
    return it->second;
  }
};

const hefesto::cmd::Value::List& list_of(const hefesto::cmd::Value& value) {
  static const hefesto::cmd::Value::List empty;
  const auto* list = std::get_if<hefesto::cmd::Value::List>(&value.data());
  return list != nullptr ? *list : empty;
}

}  // namespace

// ---- Schematic-driven LVS command ------------------------------------------

TEST_CASE("schematic lvs arguments become an lvs -layout call", LVS_SCH) {
  const platform::Path sch{"/p/inv.sch"};
  const std::vector<std::string> none;
  const auto plain = schem::parse_schematic_lvs(none);
  REQUIRE(plain);
  CHECK(schem::default_layout_cell(sch) == "inv");
  CHECK(schem::schematic_lvs_words(*plain, sch, "") == std::vector<std::string>{"-layout", "inv", "/p/inv.sch"});
  CHECK(schem::schematic_lvs_words(*plain, sch, "/pdk/sky130A_setup.tcl") ==
        std::vector<std::string>{"-layout", "inv", "/p/inv.sch", "/pdk/sky130A_setup.tcl"});
  const std::vector<std::string> words{"-json", "-layout", "top", "my.tcl", "-noflatten=a b", "log.out", "-list"};
  const auto full = schem::parse_schematic_lvs(words);
  REQUIRE(full);
  CHECK(schem::schematic_lvs_words(*full, sch, "/ignored.tcl") ==
        std::vector<std::string>{"-layout", "top", "/p/inv.sch", "my.tcl", "log.out", "-json", "-noflatten=a b",
                                 "-list"});
  const std::vector<std::vector<std::string>> bad{
      {"-layout"}, {"-layout", "a", "-layout", "b"}, {"a", "b", "c"}, {"-bogus"}, {"-LIST"}};
  for (const auto& words_bad : bad) {
    CAPTURE(words_bad);
    CHECK_FALSE(schem::parse_schematic_lvs(words_bad));
  }
}

// Scenario "LVS from the schematic tab": `schematic lvs` compares the
// active document with the layout cell named like it, through `lvs`.
TEST_CASE("LVS from the schematic tab", LVS_SCH) {
  for (const bool netgen_compat : {true, false}) {
    CAPTURE(netgen_compat);
    LvsRun r{fet_schematic(), netgen_compat};
    REQUIRE(r.run("schematic lvs /w/setup.tcl /w/comp.out").ok());
    INFO(r.s.read("comp.out"));
    INFO(r.printed());
    CHECK(r.last().clean);
    CHECK(r.s.editor.lvs.headless_status == 0);
    CHECK(r.s.read("comp.out").find("match uniquely") != std::string::npos);
    REQUIRE(r.s.editor.lvs.names2 != nullptr);  // the schematic's map, kept for cross-probing
    // `-list` gives the `lvs` command's list result.
    const auto listed = r.run("schematic lvs -layout fet /w/setup.tcl /w/comp.out -list");
    REQUIRE(listed.ok());
    CHECK_FALSE(listed.value.to_string().empty());
  }
}

TEST_CASE("schematic lvs reports a mismatch as lvs does", LVS_SCH) {
  // The bulk on the drain: a different topology.
  LvsRun r{fet_schematic("GND")};
  REQUIRE(r.run("schematic lvs -layout fet /w/setup.tcl /w/comp.out").ok());
  CHECK(r.s.editor.lvs.headless_status == 1);
  CHECK_FALSE(r.last().clean);
}

TEST_CASE("schematic lvs refuses unsaved changes and usage errors", LVS_SCH) {
  LvsRun r;
  const auto bad = r.run("schematic lvs -layout");
  REQUIRE_FALSE(bad.ok());
  CHECK(bad.raises);
  CHECK(bad.diagnostics.front().code == "SCHEM-CMD-002");
  REQUIRE(r.run("schematic wire 100 100 120 100").ok());
  const auto unsaved = r.run("schematic lvs /w/setup.tcl /w/comp.out");
  REQUIRE_FALSE(unsaved.ok());
  CHECK(unsaved.raises);
  CHECK(unsaved.diagnostics.front().code == "SCHEM-CMD-004");
  CHECK(r.s.editor.lvs.last_results.empty());
  // An `lvs` failure raises from `schematic lvs` (here: no such layout cell).
  REQUIRE(r.run("schematic save").ok());
  const auto missing = r.run("schematic lvs -layout nocell /w/setup.tcl /w/comp.out");
  REQUIRE_FALSE(missing.ok());
  CHECK(missing.raises);
  CHECK(missing.diagnostics.front().code.starts_with("LVS-"));
}

// ---- Schematic to layout cross-probing -------------------------------------

TEST_CASE("Show in layout from the schematic after schematic lvs", XPROBE) {
  LvsRun r;
  REQUIRE(r.run("schematic lvs /w/setup.tcl /w/comp.out").ok());
  const auto places = r.run("schematic lvs -tolayout d");
  REQUIRE(places.ok());
  INFO(places.value.to_string());
  REQUIRE(list_of(places.value).size() == 1);
  CHECK(list_of(list_of(places.value)[0])[3].to_string() == "nd");
  // The selected port label of `g` gives the gate's place.
  REQUIRE(r.run("schematic select instance p2").ok());
  const auto selected = r.run("schematic lvs -tolayout -selection");
  REQUIRE(selected.ok());
  REQUIRE(list_of(selected.value).size() == 1);
  CHECK(list_of(list_of(selected.value)[0])[3].to_string() == "p");
  // A net the result pairs with nothing has no layout counterpart.
  (void)r.printed();
  const auto none = r.run("schematic lvs -tolayout nope");
  REQUIRE(none.ok());
  CHECK(list_of(none.value).empty());
  CHECK(r.printed().find("no layout counterpart") != std::string::npos);
  CHECK_FALSE(r.run("schematic lvs -tolayout").ok());
}

TEST_CASE("Layout object back to the schematic after schematic lvs", XPROBE) {
  LvsRun r;
  REQUIRE(r.run("schematic lvs /w/setup.tcl /w/comp.out").ok());
  const auto back = r.run("schematic lvs -toschematic net g");
  REQUIRE(back.ok());
  const auto& list = list_of(back.value);
  INFO(back.value.to_string());
  REQUIRE(list.size() == 3);
  CHECK(list[0].to_string() == "/w/fet.sch");
  // The object is selected in the active document.
  const auto& selections = r.s.editor.schem.edit.selections;
  REQUIRE(selections.size() == 1);
  CHECK(selections.begin()->second.size() == 1);
  // A device: the result's matched device pair (layout M1000, schematic M1;
  // the result names them nfet:1000 and nfet:1).
  const auto device = r.run("schematic lvs -toschematic device M1000");
  REQUIRE(device.ok());
  INFO(device.value.to_string());
  CHECK(device.value.to_string() == "/w/fet.sch instance 0");
  CHECK(selections.begin()->second == schem::Selection{schem::ObjectRef{schem::ObjectKind::instance, 0}});
  // And from the selected transistor to the layout device.
  const auto there = r.run("schematic lvs -tolayout -selection");
  REQUIRE(there.ok());
  REQUIRE(list_of(there.value).size() == 1);
  CHECK(list_of(list_of(there.value)[0]).size() == 4);  // {use path} x y type
  (void)r.printed();
  const auto none = r.run("schematic lvs -toschematic device M9");
  REQUIRE(none.ok());
  CHECK(none.value.to_string().empty());
  CHECK(r.printed().find("no schematic counterpart") != std::string::npos);
  CHECK_FALSE(r.run("schematic lvs -toschematic pin g").ok());
}

// Internal nets and devices cross-probe through the result's matched name
// pairs (PairReport::net_pairs, device_pairs), not only the pins.
TEST_CASE("internal nets and devices cross-probe through the matching", XPROBE) {
  const std::string sch = "/p/inv.sch";
  const auto wire = [&](std::string name, std::size_t index) {
    return hefesto::netlist::NetEntry{name, name, {}, hefesto::netlist::SchematicRef{sch, {schem::ObjectKind::wire, index}}};
  };
  const auto place = [](std::string name, int x) {
    return hefesto::netlist::NetEntry{name, name, {}, hefesto::netlist::LayoutPoint{{}, {x, 0}, "metal1"}};
  };
  const auto schematic = hefesto::netlist::NameMap::make(
      {wire("A", 0), wire("mid", 1)},
      {hefesto::netlist::DeviceEntry{"XM1", {}, {}, hefesto::netlist::SchematicRef{sch, {schem::ObjectKind::instance, 2}}}});
  const auto layout = hefesto::netlist::NameMap::make(
      {place("A", 0), place("a_1_2#", 20)},
      {hefesto::netlist::DeviceEntry{"X0", {}, {}, hefesto::netlist::LayoutPoint{{}, {5, 5}, "nfet"}}});
  lvs::LvsResult result;
  lvs::PairReport top;
  top.cell1 = "inv";
  top.cell2 = "inv";
  top.pins = std::make_pair(std::vector<std::string>{"A"}, std::vector<std::string>{"A"});
  top.net_pairs = {{"A", "A"}, {"a_1_2#", "mid"}};
  top.device_pairs = {{"X0", "XM1"}};
  top.device_members = {{{"X0"}, {"XM1"}}};
  result.reports.push_back(top);
  schem::LvsSides sides{&schematic, &layout, 2, "inv", "inv"};
  const auto partners = schem::lvs_partners(result);
  const auto mid = schem::schematic_to_layout(sides, partners, {sch, {schem::ObjectKind::wire, 1}, "mid"});
  REQUIRE(mid.ok());
  CHECK(mid.value().front().point == hefesto::db::Point{20, 0});
  const auto device = schem::layout_to_schematic(sides, partners, {lvs::ObjectRef::Kind::device, "inv", "X0"});
  REQUIRE(device.ok());
  CHECK(device.value().object == schem::ObjectRef{schem::ObjectKind::instance, 2});
  // pin_partners() alone pairs only the pins.
  CHECK_FALSE(schem::schematic_to_layout(sides, schem::pin_partners(result), {sch, {schem::ObjectKind::wire, 1}, "mid"}).ok());
}

TEST_CASE("cross-probing pairs a result with its own run's name maps", XPROBE) {
  // Regression (M9 R9 review): schematic_lvs_view paired the last result
  // with names1/names2, which a later `lvs` overwrites while reading its
  // inputs even when its setup then fails, so cross-probes used another
  // run's layout map against this run's matching.
  LvsRun r;
  REQUIRE(r.run("schematic lvs /w/setup.tcl /w/comp.out").ok());
  lvs::Session& session = r.s.editor.lvs;
  const auto recorded = session.name_maps.find("fet");
  REQUIRE(recorded != session.name_maps.end());
  // What a later failed run leaves: its own maps in names1/names2.
  // (another layout's map: `d` at another place).
  session.names1 = std::make_shared<const hefesto::netlist::NameMap>(hefesto::netlist::NameMap::make(
      {hefesto::netlist::NetEntry{"d", "d", {}, hefesto::netlist::LayoutPoint{{}, {999, 999}, "metal1"}}}, {}));
  session.names2 = recorded->second.second;
  const auto view = schem::schematic_lvs_view(session, "/w/fet.sch");
  REQUIRE(view);
  CHECK(view->layout_names == recorded->second.first);
  CHECK(view->layout_names != session.names1);
  const auto places = r.run("schematic lvs -tolayout d");
  REQUIRE(places.ok());
  REQUIRE(list_of(places.value).size() == 1);
  CHECK(list_of(list_of(places.value)[0])[3].to_string() == "nd");  // this run's place, not the other map's
}

TEST_CASE("cross-probing needs an LVS run of this schematic", XPROBE) {
  LvsRun r;
  CHECK_FALSE(schem::schematic_lvs_view(r.s.editor.lvs, "/w/fet.sch"));
  const auto none = schem::show_in_layout(r.s.editor.lvs, "/w/fet.sch",
                                          schem::SchematicObject{"/w/fet.sch", {schem::ObjectKind::wire, 0}, "d"});
  REQUIRE_FALSE(none.ok());
  CHECK(none.error().code == "SCHEM-SIM-007");
  REQUIRE(r.run("schematic lvs /w/setup.tcl /w/comp.out").ok());
  const auto view = schem::schematic_lvs_view(r.s.editor.lvs, "/w/./fet.sch");
  REQUIRE(view);
  CHECK(view->sides.schematic_circuit == 2);
  CHECK(view->sides.layout_top == "fet");
  CHECK(view->sides.schematic_top == "fet");
  CHECK_FALSE(schem::schematic_lvs_view(r.s.editor.lvs, "/w/other.sch"));
}
