// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M9 R15 (task 10.1): the refinement next to an illegal class (R15-LVS-1;
// NG-HIER-11), the black-box line of a kept matched cell (R15-LVS-3;
// NG-HIER-06), the pin table of a top pair without devices (R15-LVS-4;
// NG-PIN-04) and a circuit-1 cell whose every port pin matching removed
// (R15-LVS-5; NG-SET-09). Each case runs `lvs` through the console as the
// golden replay does, once per netgen-compat mode where the modes differ.
// Written from the lvs-* specs, the decision rows and the committed captures
// only (LVS implementation team, no netgen reader).
//
// Owner: LVSCMD (tests).

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <string>
#include <vector>

#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/lvs/cmd/commands.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"

namespace {

namespace cmd = hefesto::cmd;
namespace diag = hefesto::diag;
namespace lvs = hefesto::lvs;
namespace platform = hefesto::platform;

struct Console {
  platform::PortableServices services{platform::PortableOptions{{}, {}, true, true}};
  hefesto::settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::CommandRegistry registry;
  hefesto::editor::EditorState editor;
  diag::CollectingSink sink;
  std::unique_ptr<cmd::Dispatcher> dispatcher;

  explicit Console(bool netgen_compat) {
    project.compat.netgen_compat = netgen_compat;
    REQUIRE(lvs::register_lvs_commands(registry));
    dispatcher = std::make_unique<cmd::Dispatcher>(registry, services.view(), project, script);
    dispatcher->set_editor(&editor);
    dispatcher->add_sink(sink);
    editor.lvs.console = true;
  }

  void file(const std::string& path, std::string_view text) { REQUIRE(services.files().write_atomic(path, text).ok()); }

  cmd::CommandResult lvs(std::vector<std::string> args) {
    cmd::Invocation invocation;
    invocation.name = "lvs";
    invocation.args = std::move(args);
    return dispatcher->execute(invocation);
  }

  [[nodiscard]] std::string log() {
    const auto text = services.files().read("comp.out");
    REQUIRE(text.ok());
    return text.value();
  }
};

bool has(const std::string& text, std::string_view part) {
  return text.find(part) != std::string::npos;
}

/// The text of `log` between `from` and the next line of `to`.
std::string section(const std::string& log, std::string_view from, std::string_view to) {
  const auto start = log.find(from);
  if (start == std::string::npos) {
    return {};
  }
  const auto end = log.find(to, start + from.size());
  return log.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

// NG-HIER-11's nand2: circuit 1's two pmos merge into one, circuit 2's
// second pmos is driven by B.
constexpr std::string_view kNand1 = ".subckt nand2 A B Y VDD VSS\nM1 Y A n1 VSS nmos W=1u L=0.15u\n"
                                    "M2 n1 B VSS VSS nmos W=1u L=0.15u\nM3 Y A VDD VDD pmos W=1u L=0.15u\n"
                                    "M4 Y A VDD VDD pmos W=1u L=0.15u\n.ends\n";
constexpr std::string_view kNand2 = ".subckt nand2 A B Y VDD VSS\nM1 Y A n1 VSS nmos W=1u L=0.15u\n"
                                    "M2 n1 B VSS VSS nmos W=1u L=0.15u\nM3 Y A VDD VDD pmos W=1u L=0.15u\n"
                                    "M4 Y B VDD VDD pmos W=1u L=0.15u\n.ends\n";

}  // namespace

TEST_CASE("R15-LVS-1: nets next to an illegal device class stay one class, netgen-compat ON (NG-HIER-11)",
          "[cap:lvs-comparison-algorithm][req:Iterative refinement]") {
  // Regression (M9 R15): the nets B, Y and VDD, which only the illegal pmos
  // class tells apart, were listed as three mismatch classes; netgen lists
  // them as one, and A, VSS and n1 match.
  Console console{true};
  console.file("a.spice", std::string{kNand1});
  console.file("b.spice", std::string{kNand2});
  REQUIRE(console.lvs({"a.spice nand2", "b.spice nand2", "", "comp.out"}).ok());
  const auto nets = section(console.log(), "NET mismatches", "DEVICE mismatches");
  REQUIRE_FALSE(nets.empty());
  // One class: a single divider closes it (the header's divider, one class
  // opening, one closing).
  std::size_t dividers = 0;
  for (auto at = nets.find("\n----"); at != std::string::npos; at = nets.find("\n----", at + 1)) {
    ++dividers;
  }
  CHECK(dividers == 2);
  CHECK(has(nets, "Net: B "));
  CHECK(has(nets, "Net: Y "));
  CHECK(has(nets, "Net: VDD "));
  CHECK_FALSE(has(nets, "Net: A "));
  CHECK_FALSE(has(nets, "Net: VSS "));
}

TEST_CASE("R15-LVS-3: a kept black box paired with a newly read cell logs no black-box line, netgen-compat ON "
          "(NG-HIER-06)",
          "[cap:lvs-hierarchy][req:Preparing a cell pair]") {
  // Regression (M9 R15): the second run on the console's kept databases
  // logged `Circuit 1 cell adc is a black box; will not flatten Circuit 2`
  // for the empty adc the first run read with -blackbox; netgen does not.
  // OFF keeps the line.
  const std::string empty = ".subckt adc in out\n.ends\n.subckt top a b\nX1 a b adc\n.ends\n";
  const std::string full = ".subckt adc in out\nR1 in out 1k\n.ends\n.subckt top a b\nX1 a b adc\n.ends\n";
  for (const bool compat : {true, false}) {
    Console console{compat};
    console.file("a.spice", empty);
    console.file("b.spice", empty);
    console.file("c.spice", full);
    REQUIRE(console.lvs({"a.spice top", "b.spice top", "", "comp.out", "-blackbox"}).ok());
    REQUIRE(console.lvs({"a.spice top", "c.spice top", "", "comp.out", "-blackbox"}).ok());
    const auto log = console.log();
    CHECK(has(log, "Device classes adc and adc are equivalent."));
    CHECK(has(log, "is a black box; will not flatten") == !compat);
  }
}

TEST_CASE("R15-LVS-4: a top pair without devices keeps its pin list, netgen-compat ON (NG-PIN-04)",
          "[cap:lvs-hierarchy][req:Pin matching]") {
  // Regression (M9 R15): the unpaired disconnected pin `A` of circuit 2 made
  // the top pair's pin result 0 (`Top level cell failed pin matching.`);
  // netgen keeps the list (`Cell pin lists are equivalent.`), shows `VDD!`
  // as `VDD`, and ends with the no-elements verdict. OFF keeps the result 0
  // and the name as read.
  for (const bool compat : {true, false}) {
    Console console{compat};
    console.file("a.spice", ".subckt top B VDD\n.ends\n");
    console.file("b.spice", ".subckt top A VDD!\n.ends\n");
    REQUIRE(console.lvs({"a.spice top", "b.spice top", "", "comp.out"}).ok());
    const auto log = console.log();
    CHECK(has(log, "Cell pin lists are equivalent.") == compat);
    CHECK(has(log, "Top level cell failed pin matching.") == !compat);
    CHECK(has(log, "|VDD!") == !compat);
  }
}

TEST_CASE("R15-LVS-5: a circuit-1 cell left without ports drops its instances, netgen-compat ON (NG-SET-09)",
          "[cap:lvs-hierarchy][req:Pin matching]") {
  // Regression (M9 R15): circuit 1's empty `blk`, whose pins p and q pin
  // matching removed, stayed in `top` as a pinless instance, so `top` held
  // two devices per circuit; netgen drops it, flattens circuit 2's `blk2`
  // (whose pins add no nets) and matches `top` with one device each.
  const std::string one = ".subckt XY_inv A Y\nR1 A Y 1k\n.ends\n.subckt blk p q\n.ends\n"
                          ".subckt top a y\nX1 a y XY_inv\nX2 a y blk\n.ends\n";
  const std::string two = ".subckt inv A Y\nR1 A Y 1k\n.ends\n.subckt blk2 x y\n.ends\n"
                          ".subckt top a y\nX1 a y inv\nX2 y a blk2\n.ends\n";
  Console console{true};
  console.file("a.spice", one);
  console.file("b.spice", two);
  console.file("setup.tcl",
               "equate classes \"-circuit1 XY_inv\" \"-circuit2 inv\"\n"
               "equate classes \"-circuit1 blk\" {p q} \"-circuit2 blk2\" {y x}\n");
  REQUIRE(console.lvs({"a.spice top", "b.spice top", "setup.tcl", "comp.out"}).ok());
  const auto log = console.log();
  CHECK(has(log, "Flattening instances of blk2 in cell top (1) makes a better match"));
  const auto top = section(log, "Circuit 1: top ", "Netlists match");
  CHECK(has(top, "Number of devices: 1 "));
  CHECK_FALSE(has(top, "blk"));
  CHECK(has(log, "Final result: Circuits match uniquely."));
}
