// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M9 R11 (tasks 12.1, 6.2, 6.3, 7.1, 7.2, 9.2, 10.2): the netgen commands at
// the `--netgen` console's top level (lvs::run_console_command over the
// session database), the console's `log` command, the reader and setup
// texts the NG-READ, NG-SET and NG-PROP captures show, and the `-list` pin
// order. Written from the lvs-* specs and the committed captures only (LVS
// implementation team, no netgen reader). One test per netgen-compat mode
// where the modes differ.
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
#include "hefesto/lvs/cmd/codes.hpp"
#include "hefesto/lvs/cmd/commands.hpp"
#include "hefesto/lvs/cmd/console.hpp"
#include "hefesto/lvs/read/codes.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"

namespace {

namespace cmd = hefesto::cmd;
namespace diag = hefesto::diag;
namespace lvs = hefesto::lvs;
namespace platform = hefesto::platform;

constexpr std::string_view kInv = ".subckt inv A Y VDD VSS\nM1 Y A VSS VSS nmos W=1u L=0.15u AS=1p AD=1p\n"
                                  "M2 Y A VDD VDD pmos W=2u L=0.15u\n.ends\n";

/// A console session: the dispatcher runs `lvs`, run_console_command the
/// other netgen commands on the same session database.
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
    file("setup.tcl", "# test setup\n");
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

  /// The lines printed on stdout (info) or on stderr (warnings), in order.
  [[nodiscard]] std::vector<std::string> lines(bool err) const {
    std::vector<std::string> out;
    for (const auto& d : sink.snapshot()) {
      const bool is_err = d.severity == diag::Severity::warning || d.severity == diag::Severity::error;
      if (is_err == err) {
        out.push_back(d.text);
      }
    }
    return out;
  }

  [[nodiscard]] bool printed(std::string_view text, bool err = false) const {
    for (const auto& line : lines(err)) {
      if (line == text) {
        return true;
      }
    }
    return false;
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

// ---- readnet at the console's top level (NG-READ-01, NG-READ-02) ---------------------------------

TEST_CASE("R11: readnet at the console numbers the session's files and reads a file once",
          "[cap:lvs-command][req:netgen command namespace]") {
  for (const bool compat : {true, false}) {
    Console console{compat};
    console.file("a.spice", kInv);
    console.file("b.spice", kInv);
    CHECK(text_of(console.run("readnet", {"a.spice"})) == "0");
    CHECK(text_of(console.run("readnet", {"a.spice"})) == "0");
    const auto other = console.run("readnet", {"a.spice", "5"});
    CHECK_FALSE(other.ok());
    CHECK(text_of(other) == "File is already loaded as a different file number.");
    CHECK(text_of(console.run("readnet", {"spice", "b.spice"})) == "1");
    CHECK(console.editor.lvs.loaded.count("b.spice") == 1);
    CHECK(console.editor.lvs.next_file == 2);
    // The query commands see the session's files (fails without the console
    // commands: `invalid command name`).
    console.clear();
    REQUIRE(console.run("ports", {"inv 1"}).ok());
    CHECK(console.lines(false) == std::vector<std::string>{"A", "Y", "VDD", "VSS", "Cell inv contains 4 ports."});
  }
}

TEST_CASE("R11-LVS-4: a missing SPICE file at the console, netgen-compat ON",
          "[cap:lvs-netlist-input][req:Format selection]") {
  Console console{true};
  const auto result = console.run("readnet", {"missing.spice"});
  CHECK_FALSE(result.ok());
  CHECK(text_of(result) == "-1");
  CHECK(console.printed("Error in SPICE file read: No file missing.spice", true));
  CHECK(console.editor.lvs.next_file == 0);  // a failed read takes no number (R8-1)
}

TEST_CASE("R11-LVS-4: a missing SPICE file at the console, netgen-compat OFF",
          "[cap:lvs-netlist-input][req:Format selection]") {
  Console console{false};
  const auto result = console.run("readnet", {"missing.spice"});
  CHECK_FALSE(result.ok());
  CHECK(text_of(result) == "-1");
  CHECK(console.printed("ReadNetlist: unable to find file 'missing.spice'", true));
}

TEST_CASE("R11: a file of unknown type at the console prints the message on stdout and returns -1",
          "[cap:lvs-netlist-input][req:Format selection]") {
  for (const bool compat : {true, false}) {
    Console console{compat};
    console.file("hash", "# not a netlist\n");
    const auto result = console.run("readnet", {"hash"});
    CHECK(text_of(result) == "-1");
    CHECK(console.printed("ReadNetlist: don't know type of file 'hash'"));
  }
}

// ---- lookup errors (NG-SET-03, NG-READ-13) -------------------------------------------------------

TEST_CASE("R11-LVS-5: a failed cell lookup at the console ends in a line end, netgen-compat ON",
          "[cap:lvs-setup-file][req:Cell reference syntax]") {
  Console console{true};
  console.file("a.spice", kInv);
  REQUIRE(console.run("readnet", {"a.spice"}).ok());
  CHECK(text_of(console.run("ports", {"nosuch 0"})) == "No such cell or bad file number!\n");
  CHECK(text_of(console.run("property", {"nosuch"})) == "No such cell!\n");
}

TEST_CASE("R11-LVS-5: a failed cell lookup at the console, netgen-compat OFF",
          "[cap:lvs-setup-file][req:Cell reference syntax]") {
  Console console{false};
  console.file("a.spice", kInv);
  REQUIRE(console.run("readnet", {"a.spice"}).ok());
  CHECK(text_of(console.run("ports", {"nosuch 0"})) == "No such cell or bad file number!");
}

// ---- -circuit1/-circuit2 after lvs (NG-SET-14/-15/-16) -------------------------------------------

TEST_CASE("R11: the console's later commands name the last lvs pair as -circuit1 and -circuit2, netgen-compat ON",
          "[cap:lvs-setup-file][req:Cell reference syntax]") {
  Console console{true};
  console.file("a.spice", kInv);
  console.file("b.spice", kInv);
  REQUIRE(console.lvs({"a.spice inv", "b.spice inv", "setup.tcl", "nolog"}).ok());
  console.clear();
  // Fails without the session's last pair: `No circuit has been declared
  // for comparison`.
  REQUIRE(console.run("ports", {"-circuit2 inv"}).ok());
  CHECK(console.printed("Cell inv contains 4 ports."));
}

TEST_CASE("R11: with netgen-compat OFF the console keeps no lvs pair for later commands",
          "[cap:lvs-setup-file][req:Cell reference syntax]") {
  Console console{false};
  console.file("a.spice", kInv);
  console.file("b.spice", kInv);
  REQUIRE(console.lvs({"a.spice inv", "b.spice inv", "setup.tcl", "nolog"}).ok());
  CHECK(text_of(console.run("ports", {"-circuit1 inv"})) == "No circuit has been declared for comparison");
}

// ---- call keys (NG-PROP-06, NG-SET-05, NG-HIER-13) -----------------------------------------------

TEST_CASE("R11-LVS-6: keys a card passes are netgen's class properties, netgen-compat ON",
          "[cap:lvs-setup-file][req:property default]") {
  Console console{true};
  console.file("a.spice", kInv);
  REQUIRE(console.run("readnet", {"a.spice"}).ok());
  console.clear();
  REQUIRE(console.run("property", {"default"}).ok());
  // nmos passes AS and AD: no line for them (fails without the call keys).
  CHECK_FALSE(console.printed("No property as found for device nmos"));
  CHECK(console.printed("No property ps found for device nmos"));
  CHECK(console.printed("No property as found for device pmos"));
}

TEST_CASE("R11-LVS-6: property default reports every missing key, netgen-compat OFF",
          "[cap:lvs-setup-file][req:property default]") {
  Console console{false};
  console.file("a.spice", kInv);
  REQUIRE(console.run("readnet", {"a.spice"}).ok());
  console.clear();
  REQUIRE(console.run("property", {"default"}).ok());
  CHECK(console.printed("No property as found for device nmos"));
}

TEST_CASE("R11-LVS-6: property add of a key a card passed, by mode",
          "[cap:lvs-setup-file][req:property add and type declarations]") {
  for (const bool compat : {true, false}) {
    Console console{compat};
    console.file("a.spice", kInv);
    REQUIRE(console.run("readnet", {"a.spice"}).ok());
    console.clear();
    REQUIRE(console.run("property", {"nmos 0", "add", "AS double"}).ok());
    CHECK(console.printed("Device nmos already has property named \"AS\"") == compat);
    // In both modes the key is then a property of interest of the declared type.
    CHECK(text_of(console.run("property", {"nmos 0"})).find("AS double") != std::string::npos);
  }
}

TEST_CASE("R11-LVS-6: a call passes a parameter its defined subcircuit does not declare",
          "[cap:lvs-netlist-input][req:SPICE subcircuit calls and placeholders]") {
  for (const bool compat : {true, false}) {
    Console console{compat};
    console.file("a.spice", ".subckt cdev p n\n.ends\n.subckt top a b\nX1 a b cdev v=6\n.ends\n");
    REQUIRE(console.run("readnet", {"a.spice"}).ok());
    CHECK(console.printed("Warning:  Property v passed to cell cdev which does not define a default.", true));
    // Not counted as a reader warning: no summary line.
    for (const auto& line : console.lines(false)) {
      CHECK(line.find("read with") == std::string::npos);
    }
  }
}

// ---- duplicate cells (NG-READ-05) ----------------------------------------------------------------

TEST_CASE("R11-LVS-1: duplicate-cell lines print on stdout uncounted, netgen-compat ON",
          "[cap:lvs-netlist-input][req:SPICE subcircuit definitions]") {
  Console console{true};
  console.file("buf.cdl", "* dup\n.subckt buf a\n.ends\n.subckt buf a\n.ends\n");
  REQUIRE(console.run("readnet", {"spice", "buf.cdl"}).ok());
  // Emitted with the code's severity; the console routes the code to stdout.
  CHECK(console.printed("Duplicate cell buf in file", true));
  CHECK(console.printed("Renaming original cell to buf[[0]]", true));
  for (const auto& line : console.lines(false)) {
    CHECK(line.find("read with") == std::string::npos);
  }
  diag::Diagnostic duplicate = diag::make(lvs::read_codes::kDuplicateCell, "Duplicate cell buf in file");
  CHECK(lvs::console_stream(duplicate, true) == lvs::ConsoleStream::out);
}

TEST_CASE("R11-LVS-1: duplicate-cell lines are counted warnings, netgen-compat OFF",
          "[cap:lvs-netlist-input][req:SPICE subcircuit definitions]") {
  Console console{false};
  console.file("buf.cdl", "* dup\n.subckt buf a\n.ends\n.subckt buf a\n.ends\n");
  REQUIRE(console.run("readnet", {"spice", "buf.cdl"}).ok());
  CHECK(console.printed("Duplicate cell buf in file", true));
  diag::Diagnostic duplicate = diag::make(lvs::read_codes::kDuplicateCell, "Duplicate cell buf in file");
  CHECK(lvs::console_stream(duplicate, false) == lvs::ConsoleStream::err);
}

// ---- describe, contents, nodes (NG-READ-03, NG-READ-08, NG-SET-12) -------------------------------

TEST_CASE("R11: describe and contents print netgen's texts",
          "[cap:lvs-setup-file][req:Query and output commands available to setup files]") {
  for (const bool compat : {true, false}) {
    Console console{compat};
    console.file("top.spice", "* top\n.subckt top a y\nM1 y a VDD VDD nmos W=1u L=0.15u\nR1 a n 1k\n.ends\n");
    REQUIRE(console.run("readnet", {"spice", "top.spice"}).ok());
    console.clear();
    REQUIRE(console.run("describe", {"top 0"}).ok());
    CHECK(console.lines(false) == std::vector<std::string>{"Circuit: 'top'", "Circuit top contains 2 device instances.",
                                                           "  Class: nmos                  instances:   1",
                                                           "  Class: r                     instances:   1",
                                                           "Circuit contains 4 nets."});
    console.clear();
    REQUIRE(console.run("contents", {"top 0"}).ok());
    CHECK(console.lines(false) == std::vector<std::string>{
                                      "Circuit: 'top'",
                                      "a              port                      Net #: 2",
                                      "y              port                      Net #: 1",
                                      "VDD            node                      Net #: 3",
                                      "nmos:1/drain   pin 1                     Net #: 1",
                                      "nmos:1/gate    pin 2                     Net #: 2",
                                      "nmos:1/source  pin 3                     Net #: 3",
                                      "nmos:1/bulk    pin 4                     Net #: 3",
                                      "properties     properties               ",
                                      "n              node                      Net #: 4",
                                      "r:1/end_a      pin 1                     Net #: 2",
                                      "r:1/end_b      pin 2                     Net #: 4",
                                      "properties     properties               ",
                                  });
    CHECK(text_of(console.run("nodes", {"top 0"})) == "wrong # args: should be \"nodes ?element? ?cell file?\"");
  }
}

// ---- permute default (NG-SET-19) -----------------------------------------------------------------

TEST_CASE("R11: permute default names the pin a resistor model lacks",
          "[cap:lvs-setup-file][req:permute command]") {
  for (const bool compat : {true, false}) {
    Console console{compat};
    console.file("a.spice", "* a\n.subckt rmod end_a x\nR1 end_a x 1k\n.ends\n.subckt top a b\nX1 a b rmod\n.ends\n");
    REQUIRE(console.run("readnet", {"a.spice"}).ok());
    REQUIRE(console.run("model", {"rmod 0", "resistor"}).ok());
    console.clear();
    // Fails without the message: the class silently got no pair.
    REQUIRE(console.run("permute", {"default"}).ok());
    CHECK(console.printed("No such pin end_b in model rmod"));
  }
}

// ---- log (NG-REP-05) -----------------------------------------------------------------------------

TEST_CASE("R11-LVS-2: the console's log command, netgen-compat ON", "[cap:lvs-reports][req:Log and console routing]") {
  Console console{true};
  REQUIRE(console.run("log", {"file", "x.log"}).ok());
  REQUIRE(console.run("log", {"start"}).ok());
  REQUIRE(console.run("log", {"put", "hello"}).ok());
  REQUIRE(console.run("log", {"echo", "off"}).ok());
  REQUIRE(console.run("log", {"put", "quiet"}).ok());
  REQUIRE(console.run("log", {"end"}).ok());
  REQUIRE(console.run("log", {"put", "after"}).ok());
  CHECK(console.lines(false) == std::vector<std::string>{"Logging to file \"x.log\" enabled", "hello",
                                                         "Logging to file \"x.log\" disabled", "after"});
  CHECK(text_of(console.run("log", {"bogus"})) ==
        "bad option \"bogus\": must be start, end, reset, suspend, resume, file, echo, or put");
  CHECK(text_of(console.run("log", {"file"})) == "x.log");
  const auto log = console.services.files().read(platform::Path{"x.log"});
  REQUIRE(log.ok());
  CHECK(log.value() == "hello\nquiet\n");
}

TEST_CASE("R11-LVS-2: the console's log command, netgen-compat OFF", "[cap:lvs-reports][req:Log and console routing]") {
  Console console{false};
  REQUIRE(console.run("log", {"file", "x.log"}).ok());
  REQUIRE(console.run("log", {"start"}).ok());
  REQUIRE(console.run("log", {"put", "hello"}).ok());
  REQUIRE(console.run("log", {"end"}).ok());
  CHECK(console.lines(false) == std::vector<std::string>{"hello"});
  CHECK(text_of(console.run("log", {"end"})) == "Not logging data.");
}

// Review fix (R11-LVS-2): `log file <new>` while logging printed netgen's
// `Closed old log file` line with netgen-compat OFF too.
TEST_CASE("R11-LVS-2: log file while logging, by mode", "[cap:lvs-reports][req:Log and console routing]") {
  for (const bool compat : {true, false}) {
    Console console{compat};
    REQUIRE(console.run("log", {"file", "x.log"}).ok());
    REQUIRE(console.run("log", {"start"}).ok());
    REQUIRE(console.run("log", {"file", "y.log"}).ok());
    const std::vector<std::string> lines = console.lines(false);
    INFO(compat);
    CHECK((std::find(lines.begin(), lines.end(), "Closed old log file \"x.log\".") != lines.end()) == compat);
    CHECK(text_of(console.run("log", {"end"})) == "Not logging data.");
  }
}

// ---- -list pins (NG-REP-01) ----------------------------------------------------------------------

TEST_CASE("R11-LVS-8: the -list result's pins follow netgen's net order, by mode",
          "[cap:lvs-reports][req:Structured list result]") {
  for (const bool compat : {true, false}) {
    Console console{compat};
    console.file("a.spice", kInv);
    console.file("b.spice", kInv);
    const auto result = console.lvs({"a.spice inv", "b.spice inv", "setup.tcl", "nolog", "-list"});
    REQUIRE(result.ok());
    const std::string text = result.value.to_string();
    // ON: M1 reaches Y, A, VSS first, then M2 VDD (fails without the order:
    // circuit 1's port order A Y VDD VSS). OFF keeps the port order.
    CHECK(text.find(compat ? "pins {{Y A VSS VDD} {Y A VSS VDD}}" : "pins {{A Y VDD VSS} {A Y VDD VSS}}") !=
          std::string::npos);
  }
}
