// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M9 R10 (tasks 12.1, 16.3 LVS half, LVS open items of round 9): the
// console's session database, `-noflatten` before the setup, `lvs probe
// -document`, the shared device-name rule, the case-sensitivity note, the
// missing-symbol warning of a `.sch` side, the reader notes that netgen
// does not count as warnings and the setup's `equate nodes|elements`
// messages. Written from the lvs-* specs and the committed captures only
// (LVS implementation team, no netgen reader).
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
#include "hefesto/lvs/cmd/probe.hpp"
#include "hefesto/lvs/hier/codes.hpp"
#include "hefesto/lvs/read/codes.hpp"
#include "hefesto/lvs/read/reader.hpp"
#include "hefesto/lvs/setup/setup.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"

namespace {

namespace cmd = hefesto::cmd;
namespace diag = hefesto::diag;
namespace lvs = hefesto::lvs;
namespace platform = hefesto::platform;

constexpr std::string_view kInv = ".subckt inv A Y VDD VSS\nM1 Y A VDD VDD pmos W=2u L=0.15u\n"
                                  "M2 Y A VSS VSS nmos W=1u L=0.15u\n.ends\n";
const std::string kTop = std::string{kInv} + ".subckt top A Y VDD VSS\nX1 A Y VDD VSS inv\n.ends\n";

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
    file("setup.tcl", "# test setup\n");
  }

  void file(const std::string& path, std::string_view text) { REQUIRE(services.files().write_atomic(path, text).ok()); }

  cmd::CommandResult lvs(std::vector<std::string> args) {
    cmd::Invocation invocation;
    invocation.name = "lvs";
    invocation.args = std::move(args);
    return dispatcher->execute(invocation);
  }

  [[nodiscard]] std::string printed() const {
    std::string text;
    for (const auto& d : sink.snapshot()) {
      if (d.code == lvs::cmd_codes::kOutput) {
        text += d.text + "\n";
      }
    }
    return text;
  }

  [[nodiscard]] bool emitted(std::string_view code) const {
    for (const auto& d : sink.snapshot()) {
      if (d.code == code) {
        return true;
      }
    }
    return false;
  }

  void clear() { static_cast<void>(sink.take()); }
};

bool contains(std::string_view text, std::string_view part) {
  return text.find(part) != std::string_view::npos;
}

std::string reads_of(const std::string& printed) {
  std::string out;
  std::size_t at = 0;
  while ((at = printed.find("Reading netlist file ", at)) != std::string::npos) {
    const auto end = printed.find('\n', at);
    out += printed.substr(at, end - at) + "\n";
    at = end;
  }
  return out;
}

}  // namespace

TEST_CASE("R10-LVS-5: the console reuses its loaded netlists with netgen-compat ON",
          "[cap:lvs-command][req:netgen command namespace]") {
  Console console{true};
  console.editor.lvs.console = true;
  console.file("a.spice", kTop);
  console.file("b.spice", kTop);
  console.file("c.spice", kTop);
  REQUIRE(console.lvs({"a.spice top", "b.spice top"}).ok());
  CHECK(console.editor.lvs.loaded.count("a.spice") == 1);
  CHECK(console.editor.lvs.loaded.count("b.spice") == 1);
  console.clear();
  REQUIRE(console.lvs({"a.spice top", "c.spice top"}).ok());
  // NG-ALG-05: the loaded file is not read again.
  CHECK(reads_of(console.printed()) == "Reading netlist file c.spice for c.spice top\n");
  CHECK(console.editor.lvs.headless_status == 0);
  // NG-RED-03: the session numbers its files, so c.spice is file 2 (fails
  // without the M9 R10 numbering: each run started again at 0).
  const auto& c = console.editor.lvs.loaded.at("c.spice");
  REQUIRE(c.top.has_value());
  CHECK(c.db.cells[*c.top].file == 2);
  CHECK(console.editor.lvs.next_file == 3);
}

TEST_CASE("R10-LVS-5: the console reads its netlists again with netgen-compat OFF",
          "[cap:lvs-command][req:netgen command namespace]") {
  Console console{false};
  console.editor.lvs.console = true;
  console.file("a.spice", kTop);
  console.file("c.spice", kTop);
  REQUIRE(console.lvs({"a.spice top", "c.spice top"}).ok());
  CHECK(console.editor.lvs.loaded.empty());
  console.clear();
  REQUIRE(console.lvs({"a.spice top", "c.spice top"}).ok());
  CHECK(reads_of(console.printed()) ==
        "Reading netlist file a.spice for a.spice top\nReading netlist file c.spice for c.spice top\n");
  CHECK(console.editor.lvs.next_file == 0);  // OFF: each run numbers its files 0 and 1
}

TEST_CASE("Outside the console every lvs reads its netlists", "[cap:lvs-command][req:Execution model]") {
  Console console{true};  // console flag left false: desktop and headless runs
  console.file("a.spice", kTop);
  console.file("c.spice", kTop);
  REQUIRE(console.lvs({"a.spice top", "c.spice top"}).ok());
  console.clear();
  REQUIRE(console.lvs({"a.spice top", "c.spice top"}).ok());
  CHECK(console.editor.lvs.loaded.empty());
  CHECK(contains(console.printed(), "Reading netlist file a.spice for a.spice top"));
}

TEST_CASE("The noflatten cells are announced after the reads", "[cap:lvs-hierarchy][req:Black boxes and flattening prohibitions]") {
  for (const bool on : {true, false}) {
    Console console{on};
    console.file("a.spice", kTop);
    console.file("b.spice", kTop);
    REQUIRE(console.lvs({"a.spice top", "b.spice top", "setup.tcl", "comp.out", "-noflatten={inv}"}).ok());
    const auto printed = console.printed();
    // NG-PIN-07: after the reads, before the setup file.
    const auto at = printed.find("Will not flatten instances of inv in file a.spice\n"
                                 "Will not flatten instances of inv in file b.spice\n");
    REQUIRE(at != std::string::npos);
    CHECK(at > printed.find("Reading netlist file b.spice"));
    CHECK(at < printed.find("Reading setup file"));
  }
}

TEST_CASE("A pattern-only -noflatten entry ends lvs before the setup with netgen-compat ON",
          "[cap:lvs-hierarchy][req:Black boxes and flattening prohibitions]") {
  // NG-HIER-10: the Tcl result is netgen's text with its line end, and the
  // setup file is not read (before M9 R10 the run read it and failed later).
  Console on{true};
  on.file("a.spice", kTop);
  on.file("b.spice", kTop);
  const auto result = on.lvs({"a.spice top", "b.spice top", "setup.tcl", "comp.out", "-noflatten={in.*}"});
  REQUIRE_FALSE(result.ok());
  const auto error = std::find_if(result.diagnostics.begin(), result.diagnostics.end(),
                                  [](const diag::Diagnostic& d) { return d.code == lvs::hier_codes::kNoSuchCell; });
  REQUIRE(error != result.diagnostics.end());
  CHECK(error->text == "No such cell or bad file number!\n");
  CHECK_FALSE(contains(on.printed(), "Reading setup file"));
  CHECK(on.editor.lvs.headless_status == 2);
  // OFF: the pattern prohibits inv and the run goes on (R6-21).
  Console off{false};
  off.file("a.spice", kTop);
  off.file("b.spice", kTop);
  CHECK(off.lvs({"a.spice top", "b.spice top", "setup.tcl", "comp.out", "-noflatten={in.*}"}).ok());
}

TEST_CASE("lvs probe -document probes that document's run", "[cap:lvs-command][req:Cross-probing]") {
  Console console{true};
  console.file("a.spice", kTop);
  console.file("b.spice", kTop);
  console.file("c.spice", kTop);
  REQUIRE(console.lvs({"a.spice top", "b.spice top"}).ok());
  REQUIRE(console.lvs({"c.spice top", "b.spice top"}).ok());
  // Netlist-file sides have no layout place, so a probe of a run fails with
  // `no layout counterpart`; an unknown document has no run.
  auto known = console.lvs({"probe", "net", "1", "A", "-document", "a.spice"});
  REQUIRE_FALSE(known.ok());
  CHECK(known.diagnostics.front().text == "no layout counterpart");
  auto unknown = console.lvs({"probe", "net", "1", "A", "-document", "nosuch.spice"});
  REQUIRE_FALSE(unknown.ok());
  CHECK(unknown.diagnostics.front().text == "no layout counterpart: LVS not run");
  auto missing = console.lvs({"probe", "net", "1", "A", "-document"});
  REQUIRE_FALSE(missing.ok());
  CHECK(missing.diagnostics.front().code == lvs::cmd_codes::kUsage);
}

TEST_CASE("The device-name rule is public", "[cap:lvs-command][req:Cross-probing]") {
  CHECK(lvs::device_name_matches("M1000", "nfet:1000"));
  CHECK(lvs::device_name_matches("M1000", "/1000"));
  CHECK(lvs::device_name_matches("m1000", "M1000"));
  CHECK(lvs::device_name_matches("X1", "x1"));
  CHECK_FALSE(lvs::device_name_matches("M1001", "nfet:1000"));
  CHECK_FALSE(lvs::device_name_matches("M", "nfet:"));
}

TEST_CASE("A SPICE side after a Verilog side stays case-sensitive",
          "[cap:lvs-netlist-input][req:Name matching and case sensitivity]") {
  // NG-NAME-02: the note follows the SPICE side's read; with netgen-compat
  // ON it is printed on stdout (R10-LVS-2), OFF it is a warning on stderr.
  for (const bool on : {true, false}) {
    Console console{on};
    console.file("a.v", "module top (A, Y);\ninput A;\noutput Y;\nendmodule\n");
    console.file("b.spice", ".subckt top A Y\n.ends\n");
    static_cast<void>(console.lvs({"a.v top", "b.spice top"}));
    CHECK(console.emitted(lvs::read_codes::kCaseSensitive));
    const diag::Diagnostic note = diag::make(lvs::read_codes::kCaseSensitive, "x");
    CHECK((lvs::console_stream(note, on) == lvs::ConsoleStream::out) == on);
  }
}

TEST_CASE("R10-LVS-2: undefined-cell lines are not counted as warnings with netgen-compat ON",
          "[cap:lvs-netlist-input][req:SPICE subcircuit calls and placeholders]") {
  const std::string text = ".subckt top a b\nX1 a b undefined_cell\n.ends\n";
  for (const bool on : {true, false}) {
    lvs::NetlistDb db;
    diag::CollectingSink sink;
    lvs::ReadOptions options;
    options.netgen_compat = on;
    options.sink = &sink;
    REQUIRE(lvs::read_netlist(db, lvs::Source{"x.spice", text}, lvs::Format::spice, options).ok());
    bool summary = false;
    bool undefined = false;
    for (const auto& d : sink.snapshot()) {
      summary = summary || contains(d.text, "read with 2 warnings.");
      undefined = undefined || d.text == "Call to undefined subcircuit undefined_cell";
    }
    CHECK(undefined);
    CHECK(summary == !on);  // no NG-* capture prints the summary; OFF keeps the spec's count
  }
}

TEST_CASE("equate nodes and elements in a setup file print netgen's messages",
          "[cap:lvs-comparison-algorithm][req:Forced equivalences]") {
  // NG-ALG-08 (fails without the M9 R10 fix: each line was an ignored error).
  lvs::Circuit first;
  first.source = lvs::Source{"a.spice", std::string{kTop}};
  REQUIRE(lvs::read_netlist(first.db, first.source, lvs::Format::spice, {}).ok());
  lvs::Circuit second = first;
  lvs::SetupContext context;
  context.first = &first;
  context.second = &second;
  const auto state = lvs::evaluate_setup(
      lvs::Source{"setup.tcl", "equate nodes {top 0} a {top 1} a\nequate elements R1 R1\nputs done\n"}, context);
  REQUIRE(state.ok());
  CHECK(state.value().errors == 0);
  std::vector<std::string> errors;
  for (const auto& message : state.value().log) {
    if (message.stream == lvs::SetupMessage::Stream::err) {
      errors.push_back(message.text);
    }
  }
  CHECK(errors == std::vector<std::string>{"Cell has no nodes.", "Equate elements:  cell R1 and/or R1 has no elements."});
}
