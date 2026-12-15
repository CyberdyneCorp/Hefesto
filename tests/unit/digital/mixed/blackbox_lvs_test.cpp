// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// LVS with black-boxed blocks (tasks.md 12.2; digital-flow-mixed-signal
// "LVS with black-boxed blocks", "Platform availability"; golden DF-MS-05,
// DF-MS-10, DF-MS-13): the schematic-side port list from spice/cdl, pnl or
// LEF pins (with the nl-only warning), the stubs appended to the user's
// schematic and the M9 `lvs -blackbox` run through the command API, and the
// sign-off evidence line. Native: run with magic-compat ON and OFF, same
// result (design D5).
// Owner: MIXED.

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "hefesto/digital/block/store/store.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/netlist/netlist.hpp"
#include "hefesto/digital/platform.hpp"
#include "place/place_fixture.hpp"

namespace digital = hefesto::digital;
namespace netlist = hefesto::digital::netlist;
namespace db = hefesto::db;
using digital::test::PlaceSession;

namespace {

constexpr std::string_view kLef = R"(VERSION 5.7 ;
BUSBITCHARS "[]" ;
MACRO spm
  CLASS BLOCK ;
  SIZE 100 BY 80 ;
  PIN VPWR
    DIRECTION INOUT ;
    USE POWER ;
    PORT
      LAYER met1 ;
        RECT 0 76 2 78 ;
    END
  END VPWR
  PIN VGND
    DIRECTION INOUT ;
    USE GROUND ;
    PORT
      LAYER met1 ;
        RECT 0 2 2 4 ;
    END
  END VGND
  PIN a
    DIRECTION INPUT ;
    USE SIGNAL ;
    PORT
      LAYER met1 ;
        RECT 0 30 1 31 ;
    END
  END a
  PIN b
    DIRECTION INPUT ;
    USE SIGNAL ;
    PORT
      LAYER met1 ;
        RECT 0 40 1 41 ;
    END
  END b
  PIN y
    DIRECTION OUTPUT ;
    USE SIGNAL ;
    PORT
      LAYER met1 ;
        RECT 99 40 100 41 ;
    END
  END y
END spm
END LIBRARY
)";

/// Stores block `spm` with the given views (view id -> file name, text) in the session's store.
void store_spm(PlaceSession& s, const std::vector<std::tuple<std::string, std::string, std::string>>& views) {
  digital::BlockRecord record;
  record.name = "spm";
  static const digital::test::Scratch scratch;  // the block store reads the local disk
  static int counter = 0;
  record.dir = scratch.dir / ("p" + std::to_string(++counter)) / "blocks" / "spm";
  digital::Manifest m;
  m.name = "spm";
  auto& files = digital::block_store(s.editor).files();
  for (const auto& [view, file, text] : views) {
    REQUIRE(files.create_directories(record.dir / view).ok());
    REQUIRE(files.write_atomic(record.dir / view / file, text).ok());
    digital::ViewEntry entry;
    entry.files.push_back(digital::ViewFile{view + "/" + file, std::string(64, '0'), text.size()});
    m.views[view] = entry;
  }
  record.manifest = m;
  record.loaded = true;
  digital::block_store(s.editor).put(std::move(record));
}

/// `top` with one instance u_spm of the block cell spm.
db::CellDef* top_with_spm(PlaceSession& s) {
  db::CellDef* block = s.block("spm", db::Rect{0, 0, 1000, 800}, digital::test::spm_ports());
  s.place(*s.top, *block, db::Transform{}, "u_spm");
  return s.top;
}

}  // namespace

TEST_CASE("Schematic-side ports come from spice, then pnl, then LEF pins",
          "[cap:digital-flow-mixed-signal][req:LVS with black-boxed blocks]") {
  CHECK(netlist::subckt_ports("* x\n.SUBCKT spm VPWR VGND\n+ a b y PARAMS: w=1\n.ends\n", "spm") ==
        std::vector<std::string>{"VPWR", "VGND", "a", "b", "y"});
  CHECK_FALSE(netlist::subckt_ports(".subckt other a\n.ends\n", "spm"));
  CHECK(netlist::verilog_module_ports("// powered\nmodule spm (a, b, y, data, VPWR, VGND);\n input a; input b;\n"
                                      " output y;\n input [3:2] data; inout VPWR; inout VGND;\nendmodule\n",
                                      "spm") ==
        std::vector<std::string>{"a", "b", "y", "data[3]", "data[2]", "VPWR", "VGND"});
  CHECK(netlist::verilog_module_ports("module spm (input wire [1:0] d, output \\q[0] , inout VPWR);\nendmodule",
                                      "spm") == std::vector<std::string>{"d[1]", "d[0]", "q[0]", "VPWR"});
  for (const bool compat : {true, false}) {
    PlaceSession s{compat};
    store_spm(s, {{"lef", "spm.lef", std::string{kLef}},
                  {"pnl", "spm.pnl.v", "module spm (VPWR, VGND, a, b, y);\nendmodule\n"},
                  {"spice", "spm.spice", ".subckt spm VPWR VGND b a y\n.ends\n"}});
    auto& store = digital::block_store(s.editor);
    auto box = netlist::blackbox_ports(store, *store.find("spm"));
    REQUIRE(box.ok());
    CHECK(box.value().source == netlist::PortSource::spice);
    CHECK(box.value().ports == std::vector<std::string>{"VPWR", "VGND", "b", "a", "y"});
  }
}

TEST_CASE("Only an nl view: supply pins from the LEF, with a warning (DF-MS-05)",
          "[cap:digital-flow-mixed-signal][req:LVS with black-boxed blocks]") {
  PlaceSession s;
  store_spm(s, {{"lef", "spm.lef", std::string{kLef}}, {"nl", "spm.nl.v", "module spm (a, b, y);\nendmodule\n"}});
  auto& store = digital::block_store(s.editor);
  auto box = netlist::blackbox_ports(store, *store.find("spm"));
  REQUIRE(box.ok());
  CHECK(box.value().source == netlist::PortSource::nl_and_lef);
  CHECK(box.value().ports == std::vector<std::string>{"a", "b", "y", "VPWR", "VGND"});
  REQUIRE(box.value().warnings.size() == 1);
  CHECK(box.value().warnings[0].code == digital::codes::kMismatch);
  CHECK(box.value().warnings[0].text.find("no supply pins") != std::string::npos);
  PlaceSession lef_only;
  store_spm(lef_only, {{"lef", "spm.lef", std::string{kLef}}});
  auto& store2 = digital::block_store(lef_only.editor);
  auto lef = netlist::blackbox_ports(store2, *store2.find("spm"));
  REQUIRE(lef.ok());
  CHECK(lef.value().source == netlist::PortSource::lef);
  CHECK(netlist::blackbox_subckt(lef.value()) == ".subckt spm VPWR VGND a b y\n.ends\n");
}

TEST_CASE("Pin swap at a block", "[cap:digital-flow-mixed-signal][req:LVS with black-boxed blocks]") {
  // Layout: u_spm/a wired to out1 and u_spm/y to in1. Schematic: a to in1, y to out1. spm is black-boxed
  // from its LEF pins and appended to the schematic.
  const std::string layout =
      ".subckt spm VPWR VGND a b y\n.ends\n"
      ".subckt top vccd1 vssd1 in1 in2 out1\nXu_spm vccd1 vssd1 out1 in2 in1 spm\n.ends\n";
  const std::string schematic = ".subckt top vccd1 vssd1 in1 in2 out1\nXu_spm vccd1 vssd1 in1 in2 out1 spm\n.ends\n";
  for (const bool compat : {true, false}) {
    PlaceSession s{compat};
    store_spm(s, {{"lef", "spm.lef", std::string{kLef}}});
    db::CellDef* top = top_with_spm(s);
    auto with_boxes = netlist::schematic_with_blackboxes(s.editor, *top, schematic);
    REQUIRE(with_boxes.ok());
    CHECK(with_boxes.value().find(".subckt spm VPWR VGND a b y\n.ends\n") != std::string::npos);
    auto& files = s.services.view().files;
    REQUIRE(files.create_directories("/w").ok());
    REQUIRE(files.write_atomic("/w/layout.spice", layout).ok());
    REQUIRE(files.write_atomic("/w/schematic.spice", with_boxes.value()).ok());
    const auto r = s.run("lvs /w/layout.spice /w/schematic.spice /w/nosetup.tcl /w/comp.out -blackbox");
    auto comp = files.read("/w/comp.out");
    INFO(digital::test::texts(r));
    REQUIRE(comp.ok());
    INFO(comp.value());
    // As netgen reports it (DF-MS-13's capture): the black boxes match, and the nets on u_spm/a and
    // u_spm/y (in1, out1) fail pin matching.
    CHECK(comp.value().find("Circuit 1 cell spm and Circuit 2 cell spm are black boxes.") != std::string::npos);
    CHECK(comp.value().find("Final result: Top level cell failed pin matching.") != std::string::npos);
    CHECK(comp.value().find("out1 **Mismatch**") != std::string::npos);
    CHECK(comp.value().find("in1 **Mismatch**") != std::string::npos);
    // The same netlists without the swap match.
    REQUIRE(files.write_atomic("/w/layout.spice", ".subckt spm VPWR VGND a b y\n.ends\n" + schematic).ok());
    (void)s.run("lvs /w/layout.spice /w/schematic.spice /w/nosetup.tcl /w/comp2.out -blackbox");
    auto clean = files.read("/w/comp2.out");
    REQUIRE(clean.ok());
    CHECK(clean.value().find("Netlists match uniquely") != std::string::npos);
    CHECK(clean.value().find("failed pin matching") == std::string::npos);
    (void)r;
  }
}

TEST_CASE("No sign-off evidence", "[cap:digital-flow-mixed-signal][req:LVS with black-boxed blocks]") {
  PlaceSession s;
  store_spm(s, {{"lef", "spm.lef", std::string{kLef}}});
  db::CellDef* top = top_with_spm(s);
  const auto evidence = netlist::signoff_evidence(s.editor, *top);
  REQUIRE(evidence.size() == 1);
  CHECK_FALSE(evidence[0].available);
  CHECK(evidence[0].line() == "spm: no sign-off evidence");
}

TEST_CASE("Sign-off evidence from the block's metrics attachment",
          "[cap:digital-flow-mixed-signal][req:LVS with black-boxed blocks]") {
  PlaceSession s;
  store_spm(s, {{"lef", "spm.lef", std::string{kLef}},
                {"metrics", "metrics.json",
                 R"({"design__lvs_error__count": 0, "magic__drc_error__count": 2, "power__total": 1})"}});
  auto& store = digital::block_store(s.editor);
  const auto evidence = netlist::signoff_evidence(store, *store.find("spm"));
  CHECK(evidence.available);
  CHECK(evidence.line() ==
        "spm: design__lvs_error__count 0, magic__drc_error__count 2, klayout__drc_error__count not available");
}

TEST_CASE("LVS with a block on iPad (DF-MS-10)", "[cap:digital-flow-mixed-signal][req:Platform availability]") {
  // The black boxes come from stored views only: the iPadOS store gives the same subcircuits.
  std::string text[2];
  for (const auto platform : {digital::HostPlatform::desktop, digital::HostPlatform::ipados}) {
    PlaceSession s;
    store_spm(s, {{"lef", "spm.lef", std::string{kLef}}});
    digital::block_store(s.editor).set_platform(platform);
    db::CellDef* top = top_with_spm(s);
    auto boxes = netlist::blackbox_subckts(s.editor, *top);
    REQUIRE(boxes.ok());
    text[platform == digital::HostPlatform::desktop ? 0 : 1] = boxes.value();
  }
  CHECK(text[0] == ".subckt spm VPWR VGND a b y\n.ends\n");
  CHECK(text[0] == text[1]);
}

TEST_CASE("Hierarchical LVS of a block needs its GDS and a netlist view",
          "[cap:digital-flow-mixed-signal][req:LVS with black-boxed blocks]") {
  PlaceSession s;
  store_spm(s, {{"lef", "spm.lef", std::string{kLef}}, {"gds", "spm.gds", "x"}, {"pnl", "spm.pnl.v", "module spm; endmodule"}});
  auto& store = digital::block_store(s.editor);
  auto ref = netlist::hierarchical_reference(store, *store.find("spm"));
  REQUIRE(ref.ok());
  CHECK(ref.value().filename() == "spm.pnl.v");
  PlaceSession abstract_only;
  store_spm(abstract_only, {{"lef", "spm.lef", std::string{kLef}}});
  auto& store2 = digital::block_store(abstract_only.editor);
  CHECK(netlist::hierarchical_reference(store2, *store2.find("spm")).error().code == digital::codes::kAbstractOnly);
}
