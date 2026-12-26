// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M9 R13 (tasks 7.2, 9.1, 10.1, 10.2, 12.1): the `--netgen` console's
// interactive comparison commands (R13-LVS-2; NG-ALG-07, NG-SET-11), the
// `(no pins)` line of `ports` (R13-LVS-1; NG-READ-04), and the pin table of a
// top pair that is not equivalent (R13-LVS-3, R13-LVS-4; NG-PIN-02, NG-PIN-05,
// NG-REP-07, NG-RED-03). Written from the lvs-* specs, the decision rows and
// the committed captures only (LVS implementation team, no netgen reader).
//
// Owner: LVSCMD (tests).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/lvs/cmd/commands.hpp"
#include "hefesto/lvs/cmd/console.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"

namespace {

namespace cmd = hefesto::cmd;
namespace diag = hefesto::diag;
namespace lvs = hefesto::lvs;
namespace platform = hefesto::platform;

using Lines = std::vector<std::string>;

constexpr std::string_view kNand = ".subckt nand2 A B Y VDD VSS\nM1 Y A n1 VSS nmos W=1u L=0.15u\n"
                                   "M2 n1 B VSS VSS nmos W=1u L=0.15u\nM3 Y A VDD VDD pmos W=1u L=0.15u\n"
                                   "M4 Y B VDD VDD pmos W=1u L=0.15u\n.ends\n";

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

  cmd::CommandResult run(std::string_view name, std::vector<std::string> args) {
    lvs::ConsoleEnvironment environment{editor.lvs, services.files(), project.compat.netgen_compat, sink};
    return lvs::run_console_command(environment, name, args);
  }

  [[nodiscard]] Lines lines(bool err) const {
    Lines out;
    for (const auto& d : sink.snapshot()) {
      const bool is_err = d.severity == diag::Severity::warning || d.severity == diag::Severity::error;
      if (is_err != err) {
        continue;
      }
      std::size_t start = 0;
      for (auto end = d.text.find('\n'); end != std::string::npos; end = d.text.find('\n', start)) {
        out.push_back(d.text.substr(start, end - start));
        start = end + 1;
      }
      if (start < d.text.size() || start == 0) {
        out.push_back(d.text.substr(start));
      }
    }
    return out;
  }

  /// Whether a stdout line starts with `prefix` and holds `part`.
  [[nodiscard]] bool row(std::string_view prefix, std::string_view part) const {
    const auto out = lines(false);
    return std::any_of(out.begin(), out.end(), [&](const std::string& line) {
      return line.starts_with(prefix) && line.find(part) != std::string::npos;
    });
  }

  void clear() { static_cast<void>(sink.take()); }
};

std::string text_of(const cmd::CommandResult& result) {
  if (!result.ok()) {
    return result.diagnostics.empty() ? std::string{} : result.diagnostics.front().text;
  }
  return result.value.to_string();
}

}  // namespace

// ---- R13-LVS-2: the interactive comparison commands ----------------------------------------------

TEST_CASE("R13-LVS-2: compare, iterate, verify and restart step through a pair at the console",
          "[cap:lvs-comparison-algorithm][req:Reset and stepping commands]") {
  for (const bool compat : {true, false}) {
    Console console{compat};
    console.file("a.spice", kNand);
    console.file("b.spice", kNand);
    REQUIRE(console.run("readnet", {"a.spice"}).ok());
    REQUIRE(console.run("readnet", {"b.spice"}).ok());
    console.clear();
    // Fails before M9 R13: `compare` was not a console command.
    const auto compared = console.run("compare", {"a.spice nand2", "b.spice nand2"});
    REQUIRE(compared.ok());
    CHECK(text_of(compared).empty());
    CHECK(console.row("Contents of circuit 1:  Circuit: 'nand2'", ""));
    CHECK(console.row("Subcircuit summary:", ""));
    console.clear();
    std::string last;
    for (int round = 0; round < 10 && last != "No fractures made: we're done."; ++round) {
      REQUIRE(console.run("iterate", {}).ok());
      last = console.lines(false).back();
      CHECK((last == "Please iterate again." || last == "No fractures made: we're done."));
    }
    CHECK(last == "No fractures made: we're done.");
    CHECK(text_of(console.run("verify", {"equivalent"})) == "1");
    CHECK(text_of(console.run("verify", {"unique"})) == "1");
    console.clear();
    REQUIRE(console.run("verify", {"only"}).ok());
    CHECK(console.lines(false) == Lines{"Circuits match uniquely.", "."});
    console.clear();
    REQUIRE(console.run("restart", {}).ok());
    CHECK(console.row("Subcircuit summary:", ""));
    CHECK(console.row("Number of devices: 4", "Number of devices: 4"));
    CHECK_FALSE(console.row("nmos (2)", ""));
    REQUIRE(console.run("run", {"converge"}).ok());
    CHECK(text_of(console.run("verify", {"unique"})) == "1");
  }
}

TEST_CASE("R13-LVS-2: equate nodes on a compared pair, and commands with no compared pair",
          "[cap:lvs-comparison-algorithm][req:Forced equivalences]") {
  Console console{true};
  console.file("a.spice", kNand);
  console.file("b.spice", kNand);
  REQUIRE(console.run("readnet", {"a.spice"}).ok());
  REQUIRE(console.run("readnet", {"b.spice"}).ok());
  CHECK(text_of(console.run("equate", {"nodes", "Y", "Y"})) == "Circuits not being compared, must specify netlists.");
  REQUIRE(console.run("compare", {"a.spice nand2", "b.spice nand2"}).ok());
  console.clear();
  // NG-ALG-07: names the pair does not have.
  CHECK(text_of(console.run("equate", {"nodes", "a.spice Y", "b.spice Y"})) == "0");
  CHECK(console.lines(true) == Lines{"Unable to equate nodes a.spice Y and b.spice Y."});
  CHECK(text_of(console.run("equate", {"nodes", "Y", "Y"})) == "1");
  // Any other command drops the comparison (its databases may change).
  REQUIRE(console.run("readnet", {"a.spice"}).ok());
  console.clear();
  REQUIRE(console.run("iterate", {}).ok());
  CHECK(console.lines(false) == Lines{"Need to initialize data structures first!"});
  CHECK(text_of(console.run("verify", {"unique"})) == "-1");
}

TEST_CASE("R13-LVS-2: compare of cells without devices (NG-SET-11)",
          "[cap:lvs-comparison-algorithm][req:Comparison graph]") {
  Console console{true};
  console.file("a.spice", ".subckt top a b\nX1 a b blk\n.ends\n.subckt blk p q\n.ends\n");
  console.file("b.spice", ".subckt top a b\n.ends\n");
  REQUIRE(console.run("readnet", {"a.spice"}).ok());
  REQUIRE(console.run("readnet", {"b.spice"}).ok());
  console.clear();
  REQUIRE(console.run("compare", {"a.spice top", "b.spice top"}).ok());
  CHECK(console.row("Flattening unmatched subcell blk in circuit top (0)(1 instance)", ""));
  CHECK(console.lines(false).back() == "Circuit top contains no devices.");
  const auto err = console.lines(true);
  CHECK(std::find(err.begin(), err.end(), "Cell top (1) disconnected node: a") != err.end());
}

// ---- R13-LVS-1: ports of a cell defined without ports ---------------------------------------------

TEST_CASE("R13-LVS-1: ports prints (no pins) for a cell defined without ports (NG-READ-04)",
          "[cap:lvs-setup-file][req:Query and output commands available to setup files]") {
  for (const bool compat : {true, false}) {
    Console console{compat};
    console.file("a.spice", ".subckt noport\nR1 x y 1k\n.ends\n");
    REQUIRE(console.run("readnet", {"a.spice"}).ok());
    console.clear();
    REQUIRE(console.run("ports", {"noport 0"}).ok());
    CHECK(console.lines(false) == Lines{"(no pins)", "Cell noport contains 1 ports."});
  }
}

// ---- R13-LVS-3 and R13-LVS-4: the pin table of a top pair that is not equivalent -----------------

TEST_CASE("R13-LVS-3: the pin table pairs the nets of a class in order (NG-PIN-02)",
          "[cap:lvs-hierarchy][req:Pin matching]") {
  Console on{true};
  on.file("a.spice", ".subckt top A Y\nR1 A Y 1k\nR2 A Y 2k\n.ends\n");
  on.file("b.spice", ".subckt top A Y EN\nR1 A Y 1k\nR2 A EN 2k\n.ends\n");
  REQUIRE(on.lvs({"a.spice top", "b.spice top", "", "nolog"}).ok());
  // Before M9 R13 circuit 1's pins were listed as (no matching pin).
  CHECK(on.row("A ", "|Y **Mismatch**"));
  CHECK(on.row("Y ", "|EN **Mismatch**"));
  CHECK(on.row("(no matching pin)", "|A "));
  CHECK(on.row("Top level cell failed pin matching.", ""));

  // OFF refines the classes further (R6-15); the class's nets still pair,
  // and circuit 2's EN names circuit 1's net of its class.
  Console off{false};
  off.file("a.spice", ".subckt top A Y\nR1 A Y 1k\nR2 A Y 2k\n.ends\n");
  off.file("b.spice", ".subckt top A Y EN\nR1 A Y 1k\nR2 A EN 2k\n.ends\n");
  REQUIRE(off.lvs({"a.spice top", "b.spice top", "", "nolog"}).ok());
  CHECK(off.row("(no pin, node is A)", "|EN "));
  CHECK(off.row("Top level cell failed pin matching.", ""));
}

TEST_CASE("R13-LVS-4: circuit 1 with more nets gets an empty pin table, netgen-compat ON (NG-REP-07)",
          "[cap:lvs-hierarchy][req:Pin matching]") {
  Console console{true};
  console.file("a.spice", ".subckt top a_d bq\nR1 a_d bq 1k\nR2 a_d n_s 1k\n.ends\n");
  console.file("b.spice", ".subckt top a_d bq\nR1 a_d bq 1k\n.ends\n");
  REQUIRE(console.lvs({"a.spice top", "b.spice top", "", "nolog"}).ok());
  const auto out = console.lines(false);
  const auto pins = std::find(out.begin(), out.end(), "Subcircuit pins:");
  REQUIRE(pins != out.end());
  REQUIRE(std::distance(pins, out.end()) > 3);
  CHECK(*(pins + 3) == "Cell pin lists are equivalent.");
  const auto final_line = std::find(out.begin(), out.end(), "Final result: ");
  REQUIRE(final_line != out.end());
  CHECK(*(final_line + 1) == "Netlists do not match.");
}

TEST_CASE("R13-LVS-4: with netgen-compat OFF the pins are still matched",
          "[cap:lvs-hierarchy][req:Pin matching]") {
  Console console{false};
  console.file("a.spice", ".subckt top a_d bq\nR1 a_d bq 1k\nR2 a_d n_s 1k\n.ends\n");
  console.file("b.spice", ".subckt top a_d bq\nR1 a_d bq 1k\n.ends\n");
  REQUIRE(console.lvs({"a.spice top", "b.spice top", "", "nolog"}).ok());
  const auto out = console.lines(false);
  const auto pins = std::find(out.begin(), out.end(), "Subcircuit pins:");
  REQUIRE(pins != out.end());
  REQUIRE(std::distance(pins, out.end()) > 3);
  CHECK(*(pins + 3) != "Cell pin lists are equivalent.");
}
