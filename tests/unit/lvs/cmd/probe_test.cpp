// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// lvs-command "Cross-probing", "Result browser" and "LVS status chip", M9
// R9 (LVSCMD): the matched name pairs of the structured result
// (PairReport::net_pairs, device_pairs, device_members), find_partner, the
// probe of a net or device through the two sides' name maps (flattening
// prefixes mapped back through the instance hierarchy, merged devices,
// schematic objects with and without a partner), `lvs probe net|device|pin`
// and `lvs probe clear`, and the stale chip after layout edits and
// in-memory input edits (note_input_edit). The netgen-compat setting
// changes none of it. Every netlist and name map is Hefesto-authored.
//
// Owner: LVSCMD.

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../hier/hier_fixture.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/lvs/cmd/codes.hpp"
#include "hefesto/lvs/cmd/commands.hpp"
#include "hefesto/lvs/cmd/lvs_command.hpp"
#include "hefesto/lvs/cmd/probe.hpp"
#include "hefesto/lvs/cmd/run_host.hpp"
#include "hefesto/lvs/cmd/view_model.hpp"
#include "hefesto/lvs/report/report.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"

namespace {

namespace cmd = hefesto::cmd;
namespace diag = hefesto::diag;
namespace lvs = hefesto::lvs;
namespace netlist = hefesto::netlist;
namespace platform = hefesto::platform;
namespace schem = hefesto::schem;
using hefesto::db::Point;
using lvs_hier_test::circuit;
using lvs_hier_test::kInv;

using Pair = std::pair<std::string, std::string>;

// A nand2 whose circuit-2 copy has a pfet for M4: the pair mismatches and
// nand2 is flattened into top, so top names `/nand2_1/n`.
const std::string kNand = ".subckt nand2 A B Y VDD VSS\nM1 Y A VDD VDD pfet\nM2 Y B VDD VDD pfet\n"
                          "M3 Y A n VSS nfet\nM4 n B VSS VSS nfet\n.ends\n"
                          ".subckt top A B Y VDD VSS\nXnand2_1 A B Y VDD VSS nand2\n.ends\n";

std::string nand_broken() {
  std::string two = kNand;
  two.replace(two.find("M4 n B VSS VSS nfet"), 19, "M4 n B VSS VSS pfet");
  return two;
}

netlist::NetEntry layout_net(std::string name, std::string section, Point point, std::string type = "m1") {
  return netlist::NetEntry{std::move(name), {}, std::move(section), netlist::LayoutPoint{{}, point, std::move(type)}};
}

netlist::DeviceEntry layout_device(std::string name, std::string section, Point point) {
  return netlist::DeviceEntry{std::move(name), {}, std::move(section), netlist::LayoutPoint{{}, point, "nfet"}};
}

netlist::DeviceEntry call(std::string name, std::string section, std::vector<std::string> use_path) {
  return netlist::DeviceEntry{std::move(name), std::move(use_path), std::move(section), std::monostate{}};
}

netlist::NetEntry wire(std::string name, std::size_t index) {
  return netlist::NetEntry{std::move(name), {}, {},
                           netlist::SchematicRef{"inv.sch", schem::ObjectRef{schem::ObjectKind::wire, index}}};
}

/// `lvs` over an in-memory file system with inline tasks.
struct Console {
  platform::PortableServices services{platform::PortableOptions{{}, {}, true, true}};
  hefesto::settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::CommandRegistry registry;
  hefesto::editor::EditorState editor;
  diag::CollectingSink sink;
  std::unique_ptr<cmd::Dispatcher> dispatcher;

  Console() {
    REQUIRE(lvs::register_lvs_commands(registry));
    dispatcher = std::make_unique<cmd::Dispatcher>(registry, services.view(), project, script);
    dispatcher->set_editor(&editor);
    dispatcher->add_sink(sink);
    file("setup.tcl", "# test setup\n");
  }

  void file(const std::string& path, std::string_view text) { REQUIRE(services.files().write_atomic(path, text).ok()); }

  cmd::CommandResult lvs(std::vector<std::string> args) {
    cmd::Invocation invocation;
    invocation.name = "lvs";
    invocation.args = std::move(args);
    return dispatcher->execute(invocation);
  }
};

bool has_code(const cmd::CommandResult& result, std::string_view code) {
  for (const auto& d : result.diagnostics) {
    if (d.code == code) {
      return true;
    }
  }
  return false;
}

lvs::LvsJob job(std::string document, std::string_view first, std::string_view second) {
  lvs::LvsJob out;
  out.document = std::move(document);
  out.first = circuit(first, "a.spice", 0);
  out.second = circuit(second, "b.spice", 1);
  return out;
}

std::string inv_broken() {
  std::string two{kInv};
  two.replace(two.find("VSS nfet"), 8, "VSS pfet");
  return two;
}

}  // namespace

// ------------------------------------------------------------ matched names

TEST_CASE("The structured result lists the matched nets and devices", "[cap:lvs-command][req:Cross-probing]") {
  const auto result = lvs_hier_test::run(kInv, kInv);
  REQUIRE(result.reports.size() == 1);
  const auto& report = result.reports.front();
  CHECK(report.net_pairs == std::vector<Pair>{{"A", "A"}, {"Y", "Y"}, {"VDD", "VDD"}, {"VSS", "VSS"}});
  CHECK(report.device_pairs == std::vector<Pair>{{"pfet:1", "pfet:1"}, {"nfet:2", "nfet:2"}});
  REQUIRE(report.device_members.size() == 2);
  CHECK(report.device_members[0].first == std::vector<std::string>{"pfet:1"});
}

TEST_CASE("A merged device lists all of its original devices", "[cap:lvs-command][req:Cross-probing]") {
  const std::string one = ".subckt inv A Y VDD VSS\nM1 Y A VDD VDD pfet\nM3 Y A VDD VDD pfet\n"
                          "M2 Y A VSS VSS nfet\n.ends\n";
  const std::string two = ".subckt inv A Y VDD VSS\nM1 Y A VDD VDD pfet\nM2 Y A VSS VSS nfet\n.ends\n";
  const auto result = lvs_hier_test::run(one, two);
  REQUIRE(result.reports.size() == 1);
  const auto& report = result.reports.front();
  REQUIRE(report.device_pairs.size() == 2);
  CHECK(report.device_pairs[0] == Pair{"pfet:1", "pfet:1"});
  CHECK(report.device_members[0].first == std::vector<std::string>{"pfet:1", "pfet:3"});
  CHECK(report.device_members[0].second == std::vector<std::string>{"pfet:1"});
  // The merged-away device finds the partner of the device it went into.
  const auto partner = lvs::find_partner(result, 1, lvs::ObjectRef::Kind::device, "", "pfet:3");
  REQUIRE(partner);
  CHECK(*partner == lvs::Partner{"inv", "pfet:1"});
}

TEST_CASE("Outputs are byte-identical with and without the matched names",
          "[cap:lvs-command][req:Result browser]") {
  const auto result = lvs_hier_test::run(kNand, nand_broken());
  auto bare = result;
  for (auto& report : bare.reports) {
    report.net_pairs.clear();
    report.device_pairs.clear();
    report.device_members.clear();
  }
  REQUIRE_FALSE(result.reports.back().net_pairs.empty());
  CHECK(lvs::write_comp_out(result).value() == lvs::write_comp_out(bare).value());
  CHECK(lvs::write_json(result).value() == lvs::write_json(bare).value());
  CHECK(lvs::to_list(result).value() == lvs::to_list(bare).value());
}

TEST_CASE("find_partner pairs nets, devices and pins", "[cap:lvs-command][req:Cross-probing]") {
  const auto result = lvs_hier_test::run(kInv, kInv);
  using Kind = lvs::ObjectRef::Kind;
  CHECK(lvs::find_partner(result, 1, Kind::net, "inv", "Y") == lvs::Partner{"inv", "Y"});
  CHECK(lvs::find_partner(result, 2, Kind::net, "", "vdd") == lvs::Partner{"inv", "VDD"});  // case-insensitive
  CHECK(lvs::find_partner(result, 2, Kind::device, "", "nfet:2") == lvs::Partner{"inv", "nfet:2"});
  CHECK(lvs::find_partner(result, 1, Kind::pin, "", "A") == lvs::Partner{"inv", "A"});
  CHECK_FALSE(lvs::find_partner(result, 1, Kind::net, "", "nothing"));
  CHECK_FALSE(lvs::find_partner(result, 1, Kind::net, "nand2", "Y"));  // no such pair
  CHECK_FALSE(lvs::find_partner(result, 3, Kind::net, "", "Y"));
}

// ------------------------------------------------------------ probe

TEST_CASE("Highlight unmatched net", "[cap:lvs-command][req:Cross-probing]") {
  const auto result = lvs_hier_test::run(kNand, nand_broken());
  REQUIRE(result.reports.back().cell1 == "top");
  // The layout side's map: top calls nand2 as Xnand2_1 (use nand2_1); the
  // net n is written in nand2's section in that cell's coordinates.
  const auto layout = netlist::NameMap::make(
      {layout_net("A", "", {0, 0}), layout_net("n", "nand2", {7, 8}, "li")},
      {call("Xnand2_1", "", {"nand2_1"}), layout_device("M4", "nand2", {1, 2})});
  const lvs::ProbeMaps maps{&layout, nullptr};
  lvs::ProbeRequest request;
  request.circuit = 1;
  request.name = "/nand2_1/n";
  const auto net = lvs::probe(result, maps, request);
  REQUIRE(net.ok());
  REQUIRE(net.value().layout.size() == 1);
  CHECK(net.value().layout[0] == lvs::LayoutRef{{"nand2_1"}, {7, 8}, "", "li"});
  // A device of the flattened instance: its gate place through the same use.
  request.kind = lvs::ObjectRef::Kind::device;
  request.name = "nand2_1/nfet:4";
  const auto device = lvs::probe(result, maps, request);
  REQUIRE(device.ok());
  REQUIRE(device.value().layout.size() == 1);
  CHECK(device.value().layout[0].use_path == std::vector<std::string>{"nand2_1"});
  CHECK(device.value().layout[0].point == Point{1, 2});
  // A name the map does not hold has no layout counterpart.
  request.name = "nand2_1/nfet:9";
  const auto none = lvs::probe(result, maps, request);
  REQUIRE_FALSE(none.ok());
  CHECK(none.error().code == lvs::cmd_codes::kNoCounterpart);
  CHECK(none.error().text == "no layout counterpart");
}

TEST_CASE("A probe names the run's top layout cell", "[cap:lvs-command][req:Cross-probing]") {
  // M9 R9 review: top-pair places carry an empty cell, so the result names
  // the layout side's top cell for the shell to compare with the shown one.
  const auto result = lvs_hier_test::run(kInv, kInv);
  const auto layout = netlist::NameMap::make({layout_net("Y", "", {1, 1})}, {});
  lvs::ProbeRequest request;
  request.name = "Y";
  const auto own = lvs::probe(result, lvs::ProbeMaps{&layout, nullptr}, request);
  REQUIRE(own.ok());
  CHECK(own.value().layout_top == result.reports.back().cell1);
  request.circuit = 2;  // probed from the netlist side: the layout side's cell
  const auto other = lvs::probe(result, lvs::ProbeMaps{&layout, nullptr}, request);
  REQUIRE(other.ok());
  CHECK(other.value().layout_top == result.reports.back().cell1);
  CHECK_FALSE(other.value().layout_top.empty());
}

TEST_CASE("A probed name deeper than the level limit is not resolved", "[cap:lvs-command][req:Cross-probing]") {
  const auto result = lvs_hier_test::run(kInv, kInv);
  // Every level names a call of the section `x` into itself.
  const auto layout = netlist::NameMap::make({layout_net("n", "x", {1, 1})},
                                             {call("Xx", "", {"x"}), call("Xx", "x", {"x"})});
  std::string deep;
  for (std::size_t i = 0; i < lvs::kMaxProbeLevels + 10; ++i) {
    deep += "x:x/";
  }
  lvs::ProbeRequest request;
  request.name = deep + "n";
  const auto places = lvs::probe(result, lvs::ProbeMaps{&layout, nullptr}, request);
  REQUIRE_FALSE(places.ok());
  CHECK(places.error().code == lvs::cmd_codes::kNoCounterpart);
  request.name = "x:x/x:x/n";  // within the limit
  const auto shallow = lvs::probe(result, lvs::ProbeMaps{&layout, nullptr}, request);
  REQUIRE(shallow.ok());
  CHECK(shallow.value().layout[0].use_path == std::vector<std::string>{"x", "x"});
}

TEST_CASE("A failing probe through branching prefix sections stays fast", "[cap:lvs-command][req:Cross-probing]") {
  // Regression (M9 R9 review): every level tried every call times every
  // section whose name starts the instance name, and a failing lookup
  // explored all of them, 2^40 for this name. Failed lookups are remembered.
  const auto result = lvs_hier_test::run(kInv, kInv);
  const auto layout = netlist::NameMap::make(
      {layout_net("n", "X", {1, 1})},
      {call("Xab", "", {"a"}), call("Xab", "X", {"b"}), call("Xab", "Xa", {"c"})});
  std::string deep;
  for (int i = 0; i < 40; ++i) {
    deep += "Xab/";
  }
  lvs::ProbeRequest request;
  request.name = deep + "zz";
  const auto start = std::chrono::steady_clock::now();
  const auto places = lvs::probe(result, lvs::ProbeMaps{&layout, nullptr}, request);
  CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds{5});
  REQUIRE_FALSE(places.ok());
  CHECK(places.error().code == lvs::cmd_codes::kNoCounterpart);
  request.name = deep + "n";  // the same name ending in a net of X resolves
  const auto found = lvs::probe(result, lvs::ProbeMaps{&layout, nullptr}, request);
  REQUIRE(found.ok());
  CHECK(found.value().layout.size() == 1);
}

TEST_CASE("Probing a merged device highlights all of its original devices", "[cap:lvs-command][req:Cross-probing]") {
  const std::string one = ".subckt inv A Y VDD VSS\nM1 Y A VDD VDD pfet\nM3 Y A VDD VDD pfet\n"
                          "M2 Y A VSS VSS nfet\n.ends\n";
  const std::string two = ".subckt inv A Y VDD VSS\nM1 Y A VDD VDD pfet\nM2 Y A VSS VSS nfet\n.ends\n";
  const auto result = lvs_hier_test::run(one, two);
  const auto layout =
      netlist::NameMap::make({}, {layout_device("M1", "", {1, 1}), layout_device("M3", "", {3, 3})});
  lvs::ProbeRequest request;
  request.kind = lvs::ObjectRef::Kind::device;
  request.circuit = 2;  // from the schematic side's single device to both layout devices
  request.name = "pfet:1";
  const auto places = lvs::probe(result, lvs::ProbeMaps{&layout, nullptr}, request);
  REQUIRE(places.ok());
  REQUIRE(places.value().layout.size() == 2);
  CHECK(places.value().layout[0].point == Point{1, 1});
  CHECK(places.value().layout[1].point == Point{3, 3});
  REQUIRE(places.value().partner);
  CHECK(places.value().partner->name == "pfet:1");
}

TEST_CASE("Probing a schematic net shows its layout partner", "[cap:lvs-command][req:Cross-probing]") {
  const auto result = lvs_hier_test::run(kInv, kInv);
  const auto layout = netlist::NameMap::make({layout_net("Y", "", {4, 5})}, {});
  const auto schematic = netlist::NameMap::make({wire("Y", 3), wire("A", 1)}, {});
  const lvs::ProbeMaps maps{&layout, &schematic};
  lvs::ProbeRequest request;
  request.circuit = 2;
  request.name = "Y";
  const auto places = lvs::probe(result, maps, request);
  REQUIRE(places.ok());
  CHECK(places.value().layout == std::vector<lvs::LayoutRef>{lvs::LayoutRef{{}, {4, 5}, "", "m1"}});
  REQUIRE(places.value().schematic.size() == 1);
  CHECK(places.value().schematic[0].object.index == 3);
  CHECK(places.value().note.empty());
  // The layout net Y finds its schematic wire the same way.
  request.circuit = 1;
  const auto back = lvs::probe(result, maps, request);
  REQUIRE(back.ok());
  REQUIRE(back.value().schematic.size() == 1);
  CHECK(back.value().schematic[0].object.index == 3);
  // A layout net without a schematic place says so.
  const auto layout_a = netlist::NameMap::make({layout_net("A", "", {0, 1})}, {});
  const auto schematic_y = netlist::NameMap::make({wire("Y", 3)}, {});
  request.name = "A";
  const auto lone = lvs::probe(result, lvs::ProbeMaps{&layout_a, &schematic_y}, request);
  REQUIRE(lone.ok());
  CHECK(lone.value().note == "no schematic counterpart");
}

TEST_CASE("Probing a schematic net without a partner shows no layout counterpart",
          "[cap:lvs-command][req:Cross-probing]") {
  // The schematic side has an extra nfet on its own net Q: Q has no partner.
  std::string two{kInv};
  two.insert(two.find(".ends"), "M3 Q A VSS VSS nfet W=1 L=0.15\n");
  const auto result = lvs_hier_test::run(kInv, two);
  const auto layout = netlist::NameMap::make({layout_net("Y", "", {4, 5})}, {});
  const auto schematic = netlist::NameMap::make({wire("Y", 3), wire("Q", 4)}, {});
  lvs::ProbeRequest request;
  request.circuit = 2;
  request.name = "Q";
  REQUIRE_FALSE(lvs::find_partner(result, 2, lvs::ObjectRef::Kind::net, "", "Q"));
  // M9 R10 (proposed row R10-LVS-6): the schematic object's own place is
  // still shown, with `no layout counterpart` as the note (before, the
  // probe failed and the schematic showed nothing).
  const auto places = lvs::probe(result, lvs::ProbeMaps{&layout, &schematic}, request);
  REQUIRE(places.ok());
  CHECK(places.value().layout.empty());
  REQUIRE(places.value().schematic.size() == 1);
  CHECK(places.value().schematic[0].object.index == 4);
  CHECK(places.value().note == "no layout counterpart");
  // Without any place at all the probe still fails.
  const auto none = netlist::NameMap::make({wire("Y", 3)}, {});
  const auto empty = lvs::probe(result, lvs::ProbeMaps{&layout, &none}, request);
  REQUIRE_FALSE(empty.ok());
  CHECK(empty.error().text == "no layout counterpart");
}

TEST_CASE("Probing a top net of an in-memory schematic netlisted as a subcircuit",
          "[cap:lvs-command][req:Cross-probing]") {
  // M9 R10 (round-9 open item): the LVS-mode netlist of a `.sch` side
  // writes its top cell as `.subckt inv`, so the NameMap holds the wire in
  // section `inv`; `lvs probe net 2 Y` finds it there (fails without the
  // fix: the top-level lookup found nothing).
  const auto result = lvs_hier_test::run(kInv, kInv);
  const auto layout = netlist::NameMap::make({layout_net("Y", "", {4, 5})}, {});
  const auto schematic = netlist::NameMap::make(
      {netlist::NetEntry{"Y", {}, "inv", netlist::SchematicRef{"inv.sch", schem::ObjectRef{schem::ObjectKind::wire, 7}}}},
      {});
  lvs::ProbeRequest request;
  request.circuit = 2;
  request.name = "Y";
  const auto places = lvs::probe(result, lvs::ProbeMaps{&layout, &schematic}, request);
  REQUIRE(places.ok());
  REQUIRE(places.value().schematic.size() == 1);
  CHECK(places.value().schematic[0].object.index == 7);
  CHECK(places.value().layout.size() == 1);
}

TEST_CASE("lvs probe and lvs probe clear", "[cap:lvs-command][req:Cross-probing]") {
  Console console;
  console.file("a.spice", kInv);
  console.file("b.spice", kInv);
  REQUIRE(console.lvs({"a.spice", "b.spice"}).ok());
  auto& session = console.editor.lvs;
  // Two netlist files: no name maps, so nothing has a layout place.
  const auto files_only = console.lvs({"probe", "net", "1", "Y"});
  REQUIRE_FALSE(files_only.ok());
  CHECK(has_code(files_only, lvs::cmd_codes::kNoCounterpart));
  // With a layout map for the run, the probe returns and keeps its places.
  session.name_maps["a.spice"].first =
      std::make_shared<const netlist::NameMap>(netlist::NameMap::make({layout_net("Y", "", {4, 5})}, {}));
  const auto before = session.probe_generation;
  const auto probed = console.lvs({"probe", "net", "1", "Y"});
  REQUIRE(probed.ok());
  CHECK(probed.value.to_string() == "{layout {} {} 4 5 m1}");
  REQUIRE(session.probe);
  CHECK(session.probe->layout.size() == 1);
  CHECK(session.probe_generation == before + 1);
  REQUIRE(console.lvs({"probe", "clear"}).ok());
  CHECK_FALSE(session.probe);
  CHECK(session.probe_generation == before + 2);
  // Usage errors are raised.
  const auto bad = console.lvs({"probe", "net", "3", "Y"});
  REQUIRE_FALSE(bad.ok());
  CHECK(bad.raises);
  CHECK(has_code(bad, lvs::cmd_codes::kUsage));
}

// ------------------------------------------------------------ the chip

TEST_CASE("Edit after a mismatch, then a new run", "[cap:lvs-command][req:LVS status chip]") {
  platform::InlineExecutor tasks;
  lvs::Session session;
  auto broken = job("inv", kInv, inv_broken());
  broken.layout_cells = {"inv"};
  REQUIRE(lvs::run_job(tasks, session, std::move(broken), {}).ok());
  CHECK(lvs::layout_chip(session, "inv", nullptr).text == "LVS mismatch (1)");
  CHECK(lvs::note_layout_edit(session, "inv") == 1);  // the user deletes a box in inv
  CHECK(lvs::layout_chip(session, "inv", nullptr).text == "LVS stale");
  auto fixed = job("inv", kInv, kInv);
  fixed.layout_cells = {"inv"};
  REQUIRE(lvs::run_job(tasks, session, std::move(fixed), {}).ok());
  CHECK(lvs::layout_chip(session, "inv", nullptr).text == "LVS match");
}

TEST_CASE("Netlist-file run shown until lvs -layout", "[cap:lvs-command][req:LVS status chip]") {
  platform::InlineExecutor tasks;
  lvs::Session session;
  std::vector<lvs::Session::InputStamp> stamps{{"a.spice", std::nullopt}, {"b.spice", std::nullopt}};
  REQUIRE(lvs::run_job(tasks, session, job("a.spice", kInv, inv_broken()), stamps).ok());
  CHECK(lvs::layout_chip(session, "inv", nullptr).text == "LVS mismatch (1)");
  CHECK(lvs::note_layout_edit(session, "inv") == 0);  // the user paints metal1 in inv
  CHECK(lvs::layout_chip(session, "inv", nullptr).text == "LVS mismatch (1)");
  CHECK(lvs::note_input_edit(session, "./a.spice") == 1);  // a.spice changes
  CHECK(lvs::layout_chip(session, "inv", nullptr).text == "LVS stale");
}

TEST_CASE("An in-memory schematic edit makes the chip stale", "[cap:lvs-command][req:LVS status chip]") {
  platform::InlineExecutor tasks;
  lvs::Session session;
  auto run = job("inv", kInv, kInv);
  run.layout_cells = {"inv"};
  REQUIRE(lvs::run_job(tasks, session, std::move(run), {{"lib/inv.sch", std::nullopt}}).ok());
  CHECK(lvs::layout_chip(session, "inv", nullptr).text == "LVS match");
  CHECK(lvs::note_input_edit(session, "other.sch") == 0);
  CHECK(lvs::note_input_edit(session, "lib/../lib/inv.sch") == 1);
  CHECK(lvs::layout_chip(session, "inv", nullptr).text == "LVS stale");
  CHECK(lvs::note_input_edit(session, "lib/inv.sch") == 0);  // already stale
}

TEST_CASE("The browser lists each pair's matched names", "[cap:lvs-command][req:Result browser]") {
  const auto result = lvs_hier_test::run(kInv, kInv);
  const auto model = lvs::browser_model(result);
  REQUIRE(model.pairs.size() == 1);
  CHECK(model.pairs[0].net_pairs.size() == 4);
  CHECK(model.pairs[0].device_pairs == std::vector<Pair>{{"pfet:1", "pfet:1"}, {"nfet:2", "nfet:2"}});
  CHECK_FALSE(model.comp_out.empty());
}

// ------------------------------------------------------------ console texts (M9 R9)

namespace {

std::string printed(const Console& console) {
  std::string text;
  for (const auto& d : console.sink.snapshot()) {
    if (d.code == lvs::cmd_codes::kOutput) {
      text += d.text + "\n";
    }
  }
  return text;
}

}  // namespace

TEST_CASE("The log's open and close texts with netgen-compat ON", "[cap:lvs-command][req:lvs command syntax]") {
  Console console;
  console.project.compat.netgen_compat = true;
  console.file("a.spice", kInv);
  console.file("b.spice", kInv);
  REQUIRE(console.lvs({"a.spice", "b.spice", "setup.tcl", "comp.out", "-noflatten={inv x}"}).ok());
  const auto text = printed(console);
  CHECK(lvs_hier_test::contains(text, "Will not flatten these subcells: inv x\n"));
  CHECK(lvs_hier_test::contains(text, "Comparison output logged to file comp.out\nLogging to file \"comp.out\" enabled\n\n"));
  CHECK(text.ends_with("Logging to file \"comp.out\" disabled\nLVS Done.\n"));
}

TEST_CASE("Setup errors are printed on the console's stderr", "[cap:lvs-command][req:netgen command namespace]") {
  Console console;
  console.file("a.spice", kInv);
  console.file("b.spice", kInv);
  console.file("bad.tcl", "permute default\nnosuchcommand x\n");
  REQUIRE(console.lvs({"a.spice", "b.spice", "bad.tcl", "comp.out"}).ok());
  bool error_line = false;
  for (const auto& d : console.sink.snapshot()) {
    if (d.code == lvs::cmd_codes::kOutput && d.text.starts_with("Error bad.tcl:2 (ignoring)")) {
      error_line = true;
      CHECK(d.severity == diag::Severity::warning);  // netgen's stderr; it was output on stdout
    }
    if (d.code == lvs::cmd_codes::kOutput && d.text == "LVS Done.") {
      CHECK(d.severity == diag::Severity::info);
    }
  }
  CHECK(error_line);
}

TEST_CASE("The log's open and close texts with netgen-compat OFF", "[cap:lvs-command][req:lvs command syntax]") {
  Console console;
  console.project.compat.netgen_compat = false;
  console.file("a.spice", kInv);
  console.file("b.spice", kInv);
  REQUIRE(console.lvs({"a.spice", "b.spice", "setup.tcl", "comp.out", "-noflatten={inv x}"}).ok());
  const auto text = printed(console);
  CHECK_FALSE(lvs_hier_test::contains(text, "Will not flatten these subcells"));
  CHECK_FALSE(lvs_hier_test::contains(text, "Logging to file"));
  CHECK(lvs_hier_test::contains(text, "Comparison output logged to file comp.out\n"));
  CHECK(text.ends_with("LVS Done.\n"));
}
