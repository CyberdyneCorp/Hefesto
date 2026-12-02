// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M9 R7 (openspec/changes/m9-lvs-simulation task 16.3; no netgen reader):
// schematic to layout cross-probing through the two name maps and an LVS
// partner lookup (schem/sim/crossprobe.hpp), and the schematic-driven `lvs`
// command's `.sch` side (lvs::schematic_circuit, read-only use of the public
// hefesto/lvs/cmd headers). The structured LVS result pairs only the pins of
// each compared pair (pin_partners); a device partner here comes from a
// lookup the test gives, as the LVSCMD open item would.
//
// Owner: SCHEMSIM.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <utility>
#include <vector>

#include "../cmd/cmd_fixture.hpp"
#include "hefesto/lvs/cmd/commands.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/schem/sim/crossprobe.hpp"
#include "sim_support.hpp"

namespace schem = hefesto::schem;
namespace netlist = hefesto::netlist;
namespace lvs = hefesto::lvs;
using hefesto::test::SchemSession;

#define XPROBE "[cap:schematic-simulation-integration][req:Schematic to layout cross-probing]"
#define LVS_SCH "[cap:schematic-simulation-integration][req:Schematic-driven LVS command]"

namespace {

const std::string kSchematic = "/p/inv.sch";

netlist::NetEntry schematic_net(std::string name, std::size_t wire) {
  return netlist::NetEntry{name, name, {}, netlist::SchematicRef{kSchematic, {schem::ObjectKind::wire, wire}}};
}

netlist::NetEntry layout_net(std::string name, int x, int y) {
  return netlist::NetEntry{name, name, {}, netlist::LayoutPoint{{}, {x, y}, "metal1"}};
}

// The maps of an LVS run of layout `inv` against `inv.sch`: nets `A`, `Y`,
// `VDD`, `VSS` and an internal `mid`; schematic device `XM1` (instance 4 of
// the document), layout device `X0`.
struct Run {
  netlist::NameMap schematic = netlist::NameMap::make(
      {schematic_net("A", 0), schematic_net("Y", 1), schematic_net("VDD", 2), schematic_net("VSS", 3),
       schematic_net("mid", 5)},
      {netlist::DeviceEntry{"XM1", {}, {}, netlist::SchematicRef{kSchematic, {schem::ObjectKind::instance, 4}}}});
  netlist::NameMap layout = netlist::NameMap::make(
      {layout_net("A", 0, 10), layout_net("Y", 40, 10), layout_net("VDD", 0, 50), layout_net("VSS", 0, -50),
       layout_net("a_1_2#", 20, 0)},
      {netlist::DeviceEntry{"X0", {}, {}, netlist::LayoutPoint{{}, {20, 20}, "nfet"}}});
  lvs::LvsResult result;
  schem::LvsSides sides;

  Run() {
    lvs::PairReport top;
    top.cell1 = "inv";
    top.cell2 = "inv";
    // Circuit 2's pins in circuit 1's order; an unmatched pin has none.
    top.pins = std::make_pair(std::vector<std::string>{"A", "Y", "VDD", "VSS"},
                              std::vector<std::string>{"A", "Y", "VDD", "(no matching pin)"});
    result.reports.push_back(top);
    sides.schematic = &schematic;
    sides.layout = &layout;
    sides.schematic_circuit = 2;
    sides.schematic_top = "inv";
    sides.layout_top = "inv";
  }
};

schem::SchematicObject wire(std::size_t index, std::string net) {
  return schem::SchematicObject{kSchematic, {schem::ObjectKind::wire, index}, std::move(net)};
}

}  // namespace

// Scenario "Highlight layout net from schematic": the `Y` wire shows the
// layout net matched to `Y`.
TEST_CASE("Highlight layout net from schematic", XPROBE) {
  Run run;
  const schem::LvsPartnerLookup partners = schem::pin_partners(run.result);
  const auto places = schem::schematic_to_layout(run.sides, partners, wire(1, "Y"));
  INFO((places.ok() ? std::string{} : places.error().text));
  REQUIRE(places.ok());
  REQUIRE(places.value().size() == 1);
  CHECK(places.value()[0].point == hefesto::db::Point{40, 10});
  CHECK(places.value()[0].type == "metal1");
  // An internal net and an unmatched pin have no partner in the result.
  for (const auto& object : {wire(5, "mid"), wire(3, "VSS"), wire(9, "nope")}) {
    const auto none = schem::schematic_to_layout(run.sides, partners, object);
    REQUIRE_FALSE(none.ok());
    CHECK(none.error().code == "SCHEM-SIM-007");
    CHECK(none.error().text == "no layout counterpart");
  }
  // The level's file is compared after normalisation.
  CHECK(schem::schematic_to_layout(run.sides, partners, {"/p/./inv.sch", {schem::ObjectKind::wire, 1}, "Y"}).ok());
}

// Scenario "Device back to schematic": the layout device `X0`, matched to
// `XM1`, selects schematic instance `M1`.
TEST_CASE("Device back to schematic", XPROBE) {
  Run run;
  const schem::LvsPartnerLookup lookup = [](int circuit, lvs::ObjectRef::Kind kind, std::string_view cell,
                                            std::string_view name) -> std::optional<schem::LvsPartner> {
    if (kind != lvs::ObjectRef::Kind::device || cell != "inv") return std::nullopt;
    if (circuit == 1 && name == "X0") return schem::LvsPartner{"inv", "XM1"};
    if (circuit == 2 && name == "XM1") return schem::LvsPartner{"inv", "X0"};
    return std::nullopt;
  };
  const auto back = schem::layout_to_schematic(run.sides, lookup, {lvs::ObjectRef::Kind::device, "inv", "X0"});
  REQUIRE(back.ok());
  CHECK(back.value().schematic == kSchematic);
  CHECK(back.value().object == schem::ObjectRef{schem::ObjectKind::instance, 4});
  const auto there = schem::schematic_to_layout(
      run.sides, lookup, schem::SchematicObject{kSchematic, {schem::ObjectKind::instance, 4}, {}});
  REQUIRE(there.ok());
  CHECK(there.value()[0].point == hefesto::db::Point{20, 20});
  // The result's pins alone give no device partner.
  const auto none = schem::layout_to_schematic(run.sides, schem::pin_partners(run.result),
                                               {lvs::ObjectRef::Kind::device, "inv", "X0"});
  REQUIRE_FALSE(none.ok());
  CHECK(none.error().text == "no schematic counterpart");
  // A layout pin net goes back to its wire.
  const auto net = schem::layout_to_schematic(run.sides, schem::pin_partners(run.result),
                                              {lvs::ObjectRef::Kind::net, "inv", "Y"});
  REQUIRE(net.ok());
  CHECK(net.value().object == schem::ObjectRef{schem::ObjectKind::wire, 1});
}

// The schematic as circuit 1: the lookup goes the other way.
TEST_CASE("cross-probing with the schematic as circuit 1", XPROBE) {
  Run run;
  lvs::PairReport& top = run.result.reports.front();
  std::swap(top.pins->first, top.pins->second);
  run.sides.schematic_circuit = 1;
  const auto places = schem::schematic_to_layout(run.sides, schem::pin_partners(run.result), wire(0, "A"));
  REQUIRE(places.ok());
  CHECK(places.value()[0].point == hefesto::db::Point{0, 10});
  schem::LvsSides missing = run.sides;
  missing.layout = nullptr;
  CHECK_FALSE(schem::schematic_to_layout(missing, schem::pin_partners(run.result), wire(0, "A")).ok());
}

// Scenario "LVS from schematic file": the `.sch` side of `lvs` is netlisted
// in LVS mode in memory; its text is what `schematic netlist -lvs` returns,
// and its name map points back at the schematic's wires and instances.
TEST_CASE("LVS from schematic file", LVS_SCH) {
  for (const bool compat : {true, false}) {
    CAPTURE(compat);
    SchemSession s;
    s.project().compat.xschem_compat = compat;
    hefesto::test::sim::copy_devices(s.folder().path() / "w", {"res.sym", "ipin.sym", "opin.sym"});
    s.folder().write("w/div.sch", "v {xschem version=3.4.8RC file_version=1.3}\nG {}\nK {}\nV {}\nS {}\nE {}\n"
                                  "C {res.sym} 0 0 0 0 {name=R1 value=1k}\n"
                                  "C {ipin.sym} 0 -30 0 0 {name=p1 lab=A}\n"
                                  "C {opin.sym} 0 30 0 0 {name=p2 lab=Y}\n");
    const auto path = s.folder().path() / "w/div.sch";
    REQUIRE(s.schematic({"open", path.string()}).ok());
    const auto expected = s.schematic({"netlist", "-lvs"});
    REQUIRE(expected.ok());
    hefesto::platform::LocalFileSystem files;
    const auto circuit = lvs::schematic_circuit(s.editor(), files, path, s.project().compat);
    INFO((circuit.ok() ? std::string{} : circuit.error().text));
    REQUIRE(circuit.ok());
    CHECK(circuit.value().source.bytes == expected.value.to_string());
    REQUIRE(circuit.value().names != nullptr);
    CHECK(circuit.value().names->find_layout_name("Y") != nullptr);
  }
}
