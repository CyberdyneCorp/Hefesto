// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M9 R16 (task 10.1): the pin-connection flags of unmerged devices
// (R16-LVS-1; NG-PIN-08, NG-PIN-09), the property stage of symmetry
// resolution (R16-LVS-2; NG-PIN-08, NG-PIN-11) and the property records a
// check leaves for a later run on the console's kept databases (R16-LVS-3;
// NG-PROP-05). Each case runs `lvs` through the console as the golden
// replay does, once per netgen-compat mode. Written from the lvs-* specs,
// the decision rows, the committed captures and the probe captures of
// golden-capture.yml run 52021737409 only (LVS implementation team, no
// netgen reader).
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

// NG-PIN-08's sub: a connected port C, and a dangling internal net n.
constexpr std::string_view kPortC = ".subckt sub A Y C\nR1 A Y 1k\nR2 Y C 1k\n.ends\n"
                                    ".subckt top a y c\nX1 a y c sub\n.ends\n";
constexpr std::string_view kDangling = ".subckt sub A Y\nR1 A Y 1k\nR2 Y n 1k\n.ends\n"
                                       ".subckt top a y c\nX1 a y sub\n.ends\n";
constexpr std::string_view kDanglingFirst = ".subckt sub A Y\nR1 Y n 1k\nR2 A Y 1k\n.ends\n"
                                            ".subckt top a y c\nX1 a y sub\n.ends\n";

std::string compare(bool compat, std::string_view first, std::string_view second) {
  Console console{compat};
  console.file("a.spice", std::string{first});
  console.file("b.spice", std::string{second});
  REQUIRE(console.lvs({"a.spice top", "b.spice top", "", "comp.out"}).ok());
  return console.log();
}

}  // namespace

TEST_CASE("R16-LVS-1: circuit 1's unmerged device on a dangling net is a pin-connection error, netgen-compat ON "
          "(NG-PIN-09)",
          "[cap:lvs-property-matching][req:When properties are checked]") {
  // Regression (M9 R16): only merged devices carried pin-connection flags,
  // so NG-PIN-09's sub matched without property errors; netgen flags the
  // unmerged r:2's pin on the dangling net n and names circuit 2's other
  // pin, which has no flag. OFF keeps the flags of merged devices only.
  for (const bool compat : {true, false}) {
    const auto log = compare(compat, kDangling, kPortC);
    CHECK(has(log, "Netlists match uniquely with port and property errors.") == compat);
    CHECK(has(log, "    Circuit1 instance r:2 pin n connections are no connects (1)") == compat);
    CHECK(has(log, "    Circuit2 instance r:2 pin Y connections are tied together (0)") == compat);
    CHECK(has(log, "The following cells had property errors:") == compat);
  }
}

TEST_CASE("R16-LVS-1: circuit 2's dangling net alone is no pin-connection error (NG-PIN-08)",
          "[cap:lvs-property-matching][req:When properties are checked]") {
  for (const bool compat : {true, false}) {
    const auto log = compare(compat, kPortC, kDangling);
    CHECK_FALSE(has(log, "Parallelized instances disagree on pin connections."));
    CHECK(has(log, "Netlists match uniquely with port errors."));
  }
}

TEST_CASE("R16-LVS-2: the property stage pairs circuit 2's devices in class order up to a flag that differs, "
          "netgen-compat ON (NG-PIN-08, NG-PIN-11)",
          "[cap:lvs-comparison-algorithm][req:Symmetry resolution]") {
  // Regression (M9 R16): NG-PIN-08's property stage left the resistors
  // symmetric (`Resolving symmetries by pin name.` followed); netgen's
  // stage pairs circuit 1's first resistor with circuit 2's, as circuit 2's
  // second one carries a flag. With circuit 2's flagged resistor first
  // (NG-PIN-11) the stage pairs nothing. OFF resolves both by pin name.
  for (const bool compat : {true, false}) {
    CHECK(has(compare(compat, kPortC, kDangling), "Resolving symmetries by pin name.") == !compat);
    CHECK(has(compare(compat, kPortC, kDanglingFirst), "Resolving symmetries by pin name."));
  }
}

TEST_CASE("R16-LVS-3: a passed check's combined records reach a later run, netgen-compat ON (NG-PROP-05)",
          "[cap:lvs-property-matching][req:Series/parallel network reconciliation]") {
  // Regression (M9 R16): the second `lvs` on the kept databases found
  // circuit 1's merged device with its two W=1u records and combined them
  // again under the second run's setup (`nmos (2->1)`, `Property errors
  // were found.`); netgen's second run sees one W=2u record and matches.
  // OFF keeps the records reduction left, so each run combines them under
  // its own setup.
  for (const bool compat : {true, false}) {
    Console console{compat};
    console.file("a.spice",
                 ".subckt top d g s b\nM1 d g s b nmos W=1u L=0.15u\nM2 d g s b nmos W=1u L=0.15u\n.ends\n");
    console.file("b.spice", ".subckt top d g s b\nM1 d g s b nmos W=2u L=0.15u\n.ends\n");
    console.file("setup.tcl", "property {* nmos} parallel {W add} {L critical}\n");
    console.file("default.tcl", "property default\n");
    REQUIRE(console.lvs({"a.spice top", "b.spice top", "setup.tcl", "comp.out"}).ok());
    CHECK(has(console.log(), "nmos (2->1)"));
    CHECK(has(console.log(), "Final result: Circuits match uniquely."));
    REQUIRE(console.lvs({"a.spice top", "b.spice top", "default.tcl", "comp.out"}).ok());
    const auto log = console.log();
    CHECK(has(log, "nmos (2->1)") == !compat);
    // OFF gives what a first run with `property default` gives: the two
    // records are parallel devices of equal W, which do not add to 2u.
    CHECK(has(log, "Final result: Circuits match uniquely."));
    CHECK(has(log, "Property errors were found.") == !compat);
  }
}
