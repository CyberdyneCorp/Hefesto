// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M9 R14 (tasks 6.1, 6.3, 7.1, 12.1): the console channels' Latin-1 text
// (R14-LVS-6; NG-NAME-04), the `.sim` contents order (R14-LVS-5;
// NG-READ-11), comp.json's compared values (R14-LVS-4; NG-REP-08) and the
// result of an implied `property add` (lvs-setup-file "Option words", a fix;
// NG-SET-06). Written from the lvs-* specs, the decision rows and the
// committed captures only (LVS implementation team, no netgen reader).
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


TEST_CASE("R14-LVS-6: the console channels write UTF-8 text in Latin-1 (NG-NAME-04)",
          "[cap:lvs-command][req:netgen command namespace]") {
  CHECK(lvs::latin1_channel_text("Circuit: 'top'") == "Circuit: 'top'");
  // U+00E9 twice: C3 A9 C3 A9 78 becomes E9 E9 78.
  CHECK(lvs::latin1_channel_text("\xC3\xA9\xC3\xA9x") == "\xE9\xE9x");
  // A code point above U+00FF becomes '?'; a byte that starts no sequence stays.
  CHECK(lvs::latin1_channel_text("\xE2\x82\xAC") == "?");
  CHECK(lvs::latin1_channel_text("a\xE9" "b") == "a\xE9" "b");
  CHECK(lvs::latin1_channel_text("\xC3") == "\xC3");
}

TEST_CASE("R14-LVS-5: contents lists a .sim record's nets in field order (NG-READ-11)",
          "[cap:lvs-netlist-input][req:.sim input]") {
  for (const bool compat : {true, false}) {
    Console console{compat};
    console.file("t.sim", "| units: 100\nn a b c 2 4 10 20\np a b d 2 8\n");
    REQUIRE(console.run("readnet", {"sim", "t.sim"}).ok());
    console.clear();
    REQUIRE(console.run("contents", {"t.sim 0"}).ok());
    const auto out = console.lines(false);
    REQUIRE(out.size() > 4);
    // Before M9 R14 the nets came in pin order (b, a, c).
    CHECK(out[1].starts_with("a "));
    CHECK(out[1].ends_with("Net #: 2"));
    CHECK(out[2].starts_with("b "));
    CHECK(out[3].starts_with("c "));
    CHECK(console.row("p1/drain", "Net #: 1"));
  }
}

TEST_CASE("An implied add of {key tolerance} returns an empty result (NG-SET-06)",
          "[cap:lvs-setup-file][req:property add and type declarations]") {
  for (const bool compat : {true, false}) {
    Console console{compat};
    // Regression: before M9 R14 `{w2 0.02}` returned the bad-option text too.
    console.file("c.spice", ".subckt top a b\nX1 a b cdev\n.ends\n");
    REQUIRE(console.run("readnet", {"c.spice"}).ok());
    const auto tolerance = console.run("property", {"cdev 0", "w2 0.02"});
    REQUIRE(tolerance.ok());
    CHECK(text_of(tolerance).empty());
    const auto typed = console.run("property", {"cdev 0", "nf integer"});
    REQUIRE(typed.ok());
    CHECK(text_of(typed).starts_with("bad option \"nf integer\""));
    const auto list = text_of(console.run("property", {"cdev 0"}));
    CHECK(list.find("{w2 double 0.02}") != std::string::npos);
    CHECK(list.find("{nf integer 0}") != std::string::npos);
  }
}

TEST_CASE("R14-LVS-4: comp.json holds the compared values of a series-merged pair (NG-REP-08)",
          "[cap:lvs-reports][req:JSON file]") {
  for (const bool compat : {true, false}) {
    Console console{compat};
    console.file("a.spice", "* a\n.subckt top a b\nR1 a m 1k\nR2 m b 1k\n.ends\n");
    console.file("b.spice", "* b\n.subckt top a b\nR1 a b 3k\n.ends\n");
    REQUIRE(console.lvs({"a.spice top", "b.spice top", "", "comp.out", "-json"}).ok());
    const auto json = console.services.files().read("comp.json");
    REQUIRE(json.ok());
    INFO(json.value());
    // Before M9 R14 the first record's value (1000) was written.
    CHECK(json.value().find("[\"value\", \"2000.0\"]") != std::string::npos);
    CHECK(json.value().find("[\"value\", \"3000.0\"]") != std::string::npos);
    CHECK(json.value().find("\"1000") == std::string::npos);
  }
}

TEST_CASE("A second lvs pairs a kept matched cell with a newly read one (NG-HIER-06)",
          "[cap:lvs-hierarchy][req:Compare queue construction]") {
  // Regression (M9 R14): a cell the first run matched (netgen-compat ON, the
  // console's kept databases, Session::loaded) was never paired again, so the
  // second run flattened the newly read file's `sub` as unmatched.
  Console console{true};
  const std::string text = ".subckt sub a b\nR1 a b 1k\n.ends\n.subckt top a b\nX1 a b sub\n.ends\n";
  console.file("a.spice", text);
  console.file("b.spice", text);
  console.file("c.spice", text);
  REQUIRE(console.lvs({"a.spice top", "b.spice top", "", "comp.out"}).ok());
  REQUIRE(console.lvs({"a.spice top", "c.spice top", "", "comp.out"}).ok());
  const auto log = console.services.files().read("comp.out");
  REQUIRE(log.ok());
  CHECK(log.value().find("Flattening unmatched subcell") == std::string::npos);
  CHECK(log.value().find("Device classes sub and sub are equivalent.") != std::string::npos);
}

TEST_CASE("A second lvs on the same kept databases does not compare a matched pair again (NG-RED-05)",
          "[cap:lvs-hierarchy][req:Compare queue construction]") {
  Console console{true};
  const std::string text = ".subckt sub a b\nR1 a b 1k\n.ends\n.subckt top a b\nX1 a b sub\n.ends\n";
  console.file("a.spice", text);
  console.file("b.spice", text);
  REQUIRE(console.lvs({"a.spice top", "b.spice top", "", "comp.out"}).ok());
  REQUIRE(console.lvs({"a.spice top", "b.spice top", "", "comp.out"}).ok());
  const auto log = console.services.files().read("comp.out");
  REQUIRE(log.ok());
  CHECK(log.value().find("Flattening unmatched subcell") == std::string::npos);
  CHECK(log.value().find("Device classes sub and sub are equivalent.") == std::string::npos);
  CHECK(log.value().find("Device classes top and top are equivalent.") != std::string::npos);
}

// ---- R14-LVS-1: print, exhaustive, symmetries, matching and reinitialize -------------------------

namespace {

constexpr std::string_view kSym = ".subckt sym a g b s\nM1 a g m s nmos W=1u L=0.15u\nM2 m g b s nmos W=1u L=0.15u\n"
                                  "M3 a g n s nmos W=1u L=0.15u\nM4 n g b s nmos W=1u L=0.15u\n.ends\n";

void compare_sym(Console& console) {
  console.file("a.spice", kSym);
  console.file("b.spice", kSym);
  REQUIRE(console.run("readnet", {"a.spice"}).ok());
  REQUIRE(console.run("readnet", {"b.spice"}).ok());
  REQUIRE(console.run("compare", {"a.spice sym", "b.spice sym"}).ok());
  console.clear();
}

}  // namespace

TEST_CASE("R14-LVS-1: exhaustive, symmetries, matching and print on a compared pair (NG-ALG-09)",
          "[cap:lvs-comparison-algorithm][req:Reset and stepping commands]") {
  for (const bool compat : {true, false}) {
    Console console{compat};
    compare_sym(console);
    // Before M9 R14 these were not console commands.
    REQUIRE(console.run("exhaustive", {"off"}).ok());
    CHECK(console.lines(false) == Lines{"Exhaustive subdivision DISABLED."});
    console.clear();
    REQUIRE(console.run("exhaustive", {"on"}).ok());
    CHECK(console.lines(false) == Lines{"Exhaustive subdivision ENABLED."});
    REQUIRE(console.run("run", {"converge"}).ok());
    console.clear();
    REQUIRE(console.run("symmetries", {}).ok());
    CHECK(console.row("  (1)m", ""));
    CHECK(console.row("  (2)n", ""));
    CHECK(text_of(console.run("matching", {"node", "a"})) == "a");
    CHECK(text_of(console.run("matching", {"g"})) == "g");
    CHECK(text_of(console.run("print", {"queue"})).empty());
    CHECK(text_of(console.run("print", {"-list", "nodes"})).find("{m n m n}") != std::string::npos);
  }
}

TEST_CASE("R14-LVS-1: reinitialize clears the console's LVS database (NG-ALG-09)",
          "[cap:lvs-command][req:netgen command namespace]") {
  for (const bool compat : {true, false}) {
    Console console{compat};
    compare_sym(console);
    REQUIRE(console.run("reinitialize", {}).ok());
    CHECK(console.editor.lvs.loaded.empty());
    CHECK(console.editor.lvs.console_comparison == nullptr);
    REQUIRE(console.run("iterate", {}).ok());
    CHECK(console.lines(false) == Lines{"Need to initialize data structures first!"});
    CHECK_FALSE(console.run("matching", {"a"}).ok());
  }
}
