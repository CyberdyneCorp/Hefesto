// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `mazeroute` (capability scripting-auxiliary-tools, "Netlist maze-routing
// script"; Q-SCRIPT-30, Q-SCRIPT-60..62). `iroute` is replaced by a fake
// that records the words it is given and answers with scripted results.

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <deque>
#include <functional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/cmd/registry.hpp"
#include "hefesto/tools/commands.hpp"
#include "hefesto/tools/diag_codes.hpp"
#include "hefesto/tools/mazeroute.hpp"
#include "hefesto/ui/state.hpp"
#include "tools_fixture.hpp"

namespace tools = hefesto::tools;
namespace cmd = hefesto::cmd;
using tools::test::Session;

namespace {

using Words = std::vector<std::string>;

/// The words of `iroute route -dlabel <d> -slabel <s> -timeout 3`.
Words route(const std::string& d, const std::string& s) {
  return {"route", "-dlabel", d, "-slabel", s, "-timeout", "3"};
}

/// A session whose `iroute` is a fake: each call is recorded; the answers
/// are taken from `answers` in order (`Route success` once they run out).
struct FakeIroute {
  Session s;
  std::vector<Words> calls;
  std::deque<cmd::CommandResult> answers;
  /// Called on each route before it answers (e.g. to press the interrupt).
  std::function<void(std::size_t)> on_call;

  FakeIroute() {
    s.registry.replace({"iroute", "iroute [cmd [args]]", "fake",
                        [this](cmd::CommandContext&, const cmd::Invocation& inv) {
                          calls.push_back(inv.args);
                          if (on_call) {
                            on_call(calls.size());
                          }
                          if (answers.empty()) {
                            return cmd::CommandResult::success(cmd::Value{"Route success"});
                          }
                          cmd::CommandResult r = std::move(answers.front());
                          answers.pop_front();
                          return r;
                        }},
                       cmd::CommandRegistry::default_client("iroute"));
  }
};

/// A runner that records the words and answers `Route <answer>` from a list.
class ScriptedRunner final : public tools::CommandRunner {
 public:
  explicit ScriptedRunner(std::vector<std::string> answers) : answers_(std::move(answers)) {}
  std::vector<Words> calls;

  cmd::CommandResult run(const Words& words) override {
    calls.push_back(words);
    const std::size_t i = calls.size() - 1;
    return cmd::CommandResult::success(cmd::Value{i < answers_.size() ? answers_[i] : std::string{}});
  }

 private:
  std::vector<std::string> answers_;
};

tools::MazeRouteSummary route_text(const std::string& text, tools::CommandRunner& runner,
                                   tools::NetLineRules rules = tools::NetLineRules::script) {
  std::istringstream in{text};
  tools::MazeRouteOptions options;
  options.lines = rules;
  return tools::route_net_file(in, runner, options);
}

}  // namespace

TEST_CASE("mazeroute routes each net as a chain, destination before source",
          "[cap:scripting-auxiliary-tools][req:Netlist maze-routing script]") {
  // Scenario "Chain routing order": a<-b, b<-c, d<-e.
  FakeIroute f;
  f.s.write("/work/f.net", " Netlist File\na\nb\nc\n\nd\ne\n");
  const auto r = f.s.run("mazeroute f.net");
  REQUIRE(r.ok());
  CHECK(r.value.to_string().empty());  // the procedure's result (its `while`)
  CHECK(f.calls == std::vector<Words>{route("a", "b"), route("b", "c"), route("d", "e")});
  // The Tcl result of each route is discarded.
  CHECK(tools::test::texts(r, "TOOLS-").empty());
}

TEST_CASE("mazeroute falls back to <netfile>.net and prefers the name as given",
          "[cap:scripting-auxiliary-tools][req:Netlist maze-routing script]") {
  FakeIroute f;
  f.s.write("/work/f.net", "h\nx\ny\n");
  REQUIRE(f.s.run("mazeroute f").ok());
  CHECK(f.calls == std::vector<Words>{route("x", "y")});

  f.calls.clear();
  f.s.write("/work/f", "h\np\nq\n");
  REQUIRE(f.s.run("mazeroute f").ok());
  CHECK(f.calls == std::vector<Words>{route("p", "q")});

  // `mazeroute f.net` with only f.net.net is the fallback too (Q-SCRIPT-30).
  f.calls.clear();
  f.s.write("/work/g.net.net", "h\nu\nv\n");
  REQUIRE(f.s.run("mazeroute /work/g.net").ok());
  CHECK(f.calls == std::vector<Words>{route("u", "v")});
}

TEST_CASE("mazeroute reports a netlist file it cannot read and answers 1",
          "[cap:scripting-auxiliary-tools][req:Netlist maze-routing script]") {
  FakeIroute f;
  const auto r = f.s.run("mazeroute nothere");
  REQUIRE(r.ok());  // `return 1`, not a Tcl error
  CHECK(r.value.to_string() == "1");
  REQUIRE(tools::test::texts(r, "TOOLS-MAZE-002") == std::vector<std::string>{"Can't read netlist file nothere"});
  CHECK(r.diagnostics.front().severity == hefesto::diag::Severity::warning);
  CHECK(f.calls.empty());
}

TEST_CASE("mazeroute throws the first line away, even a terminal",
          "[cap:scripting-auxiliary-tools][req:Netlist maze-routing script]"
          "[req:Netlist file format for maze routing]") {
  ScriptedRunner runner{{}};
  CHECK(route_text("a\nb\nc\n", runner).routes == 1);
  CHECK(runner.calls == std::vector<Words>{{"iroute", "route", "-dlabel", "b", "-slabel", "c", "-timeout", "3"}});

  ScriptedRunner empty{{}};
  CHECK(route_text("", empty).routes == 0);
  CHECK(route_text("only a header", empty).routes == 0);
  CHECK(empty.calls.empty());
}

TEST_CASE("mazeroute separates nets at empty lines and reads Tcl's line ends",
          "[cap:scripting-auxiliary-tools][req:Netlist maze-routing script]"
          "[req:Netlist file format for maze routing]") {
  // Several empty lines, CRLF and CR line ends, a last line with no line end.
  ScriptedRunner runner{{}};
  const auto summary = route_text("h\r\na\r\nb\r\n\r\n\r\n\rc\rd\n\ne\nf", runner);
  CHECK(summary.nets == 3);
  CHECK(summary.routes == 3);
  const std::vector<Words> expected{{"iroute", "route", "-dlabel", "a", "-slabel", "b", "-timeout", "3"},
                                    {"iroute", "route", "-dlabel", "c", "-slabel", "d", "-timeout", "3"},
                                    {"iroute", "route", "-dlabel", "e", "-slabel", "f", "-timeout", "3"}};
  CHECK(runner.calls == expected);
}

TEST_CASE("mazeroute issues no route for a net with one terminal",
          "[cap:scripting-auxiliary-tools][req:Netlist maze-routing script]") {
  // Magic's script: a lone terminal is only a destination; the next net
  // starts fresh after the empty line (the helper's Q-LEGACY-49 rule is the
  // maze helper's, not this command's).
  FakeIroute f;
  f.s.write("/work/f.net", "h\nlone\n\nx\ny\n\nlast\n");
  REQUIRE(f.s.run("mazeroute f.net").ok());
  CHECK(f.calls == std::vector<Words>{route("x", "y")});
}

TEST_CASE("mazeroute passes terminal names as single words",
          "[cap:scripting-auxiliary-tools][req:Netlist maze-routing script]") {
  // SCRIPT-AUX-02's file: terminals with a leading space stay terminals in
  // both settings, and each name is one word of the route command.
  for (const bool compat : {true, false}) {
    FakeIroute f;
    f.s.project.compat.magic_compat = compat;
    f.s.write("/work/f.net", " Netlist File\nnet1\n a/1\n b/1\n");
    REQUIRE(f.s.run("mazeroute f.net").ok());
    CHECK(f.calls == std::vector<Words>{route("net1", " a/1"), route(" a/1", " b/1")});
  }
}

TEST_CASE("routenet's acceptance of an iroute result",
          "[cap:scripting-auxiliary-tools][req:Netlist maze-routing script]") {
  CHECK(tools::route_result_accepted("Route success"));
  CHECK(tools::route_result_accepted("Route best before interrupt"));
  CHECK(tools::route_result_accepted("Route already routed"));
  CHECK_FALSE(tools::route_result_accepted("Route failure"));
  CHECK_FALSE(tools::route_result_accepted("Route unroutable"));
  CHECK_FALSE(tools::route_result_accepted("Route interrupted"));
  CHECK_FALSE(tools::route_result_accepted(""));
  CHECK_FALSE(tools::route_result_accepted("route success"));

  // mazeroute itself goes on after a failed route (it ignores the result).
  ScriptedRunner runner{{"Route failure", "Route already routed", "Route unroutable", "Route success"}};
  const auto summary = route_text("h\na\nb\nc\nd\ne\n", runner);
  CHECK(summary.routes == 4);
  CHECK(summary.accepted == 2);
  CHECK_FALSE(summary.stopped);
  CHECK_FALSE(summary.error);
}

TEST_CASE("mazeroute stops at a route that raises a Tcl error",
          "[cap:scripting-auxiliary-tools][req:Netlist maze-routing script]") {
  FakeIroute f;
  f.answers.push_back(cmd::CommandResult::success(cmd::Value{"Route success"}));
  f.answers.push_back(
      cmd::CommandResult::raised(hefesto::diag::make(tools::codes::kUsage, "bad route")));
  f.s.write("/work/f.net", "h\na\nb\nc\nd\n");
  const auto r = f.s.run("mazeroute f.net");
  CHECK_FALSE(r.ok());
  CHECK(r.raises);
  CHECK(tools::test::texts(r, "TOOLS-USAGE") == std::vector<std::string>{"bad route"});
  CHECK(f.calls.size() == 2);
}

TEST_CASE("a failed route stops mazeroute only in strict mode",
          "[cap:scripting-auxiliary-tools][req:Netlist maze-routing script]") {
  // A failed command raises a Tcl error only in strict mode (scripting-api),
  // which ends the procedure; otherwise the script goes on.
  for (const bool strict : {false, true}) {
    FakeIroute f;
    f.s.script.strict = strict;
    f.answers.push_back(cmd::CommandResult::failure(hefesto::diag::make(tools::codes::kUsage, "no route")));
    f.s.write("/work/f.net", "h\na\nb\nc\n");
    const auto r = f.s.run("mazeroute f.net");
    CHECK(r.ok() == !strict);
    CHECK(f.calls.size() == (strict ? 1U : 2U));
  }
}

TEST_CASE("mazeroute without an iroute command is Tcl's invalid command name",
          "[cap:scripting-auxiliary-tools][req:Netlist maze-routing script]") {
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, true, true}};
  hefesto::settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::CommandRegistry registry;
  REQUIRE(tools::register_tools_commands(registry));
  cmd::Dispatcher dispatcher{registry, services.view(), project, script};
  REQUIRE(services.files().write_atomic("/f.net", "h\na\nb\nc\n").ok());
  const auto r = dispatcher.execute({"mazeroute", {"/f.net"}, cmd::Origin::script, std::nullopt});
  CHECK_FALSE(r.ok());
  CHECK(r.raises);
  REQUIRE_FALSE(r.diagnostics.empty());
  CHECK(r.diagnostics.front().text == "invalid command name \"iroute\"");
  CHECK(r.diagnostics.size() == 1);  // the first route ends the file
}

TEST_CASE("mazeroute's usage", "[cap:scripting-auxiliary-tools][req:Netlist maze-routing script]") {
  FakeIroute f;
  for (const char* line : {"mazeroute", "mazeroute a b"}) {
    const auto r = f.s.run(line);
    CHECK_FALSE(r.ok());
    CHECK(r.raises);
    CHECK(tools::test::texts(r, "TOOLS-USAGE") ==
          std::vector<std::string>{"wrong # args: should be \"mazeroute netfile\""});
  }
  CHECK(f.calls.empty());
}

TEST_CASE("mazeroute routes comment and blank-looking lines as terminals with magic-compat ON",
          "[cap:scripting-auxiliary-tools][req:Netlist maze-routing script]") {
  // Q-SCRIPT-60 ON: only an empty line separates nets (mazeroute.tcl:24).
  FakeIroute f;
  f.s.write("/work/f.net", "h\n# c\na\n  \nb\n");
  REQUIRE(f.s.run("mazeroute f.net").ok());
  CHECK(f.calls == std::vector<Words>{route("# c", "a"), route("a", "  "), route("  ", "b")});
}

TEST_CASE("mazeroute skips comments and separates at blank lines with magic-compat OFF",
          "[cap:scripting-auxiliary-tools][req:Netlist maze-routing script]") {
  // Q-SCRIPT-60 OFF: a `#` line is a comment (it does not end the net), a
  // line of spaces and tabs separates nets.
  FakeIroute f;
  f.s.project.compat.magic_compat = false;
  f.s.write("/work/f.net", "h\n# c\na\n#x\nb\n \t \nc\nd\n");
  REQUIRE(f.s.run("mazeroute f.net").ok());
  CHECK(f.calls == std::vector<Words>{route("a", "b"), route("c", "d")});
}

TEST_CASE("an interrupt stops one route of mazeroute with magic-compat ON",
          "[cap:scripting-auxiliary-tools][req:Netlist maze-routing script]") {
  // Q-SCRIPT-61 ON: Magic's Tcl dispatch clears the interrupt before every
  // command, so only the route running then is interrupted.
  FakeIroute f;
  f.on_call = [&f](std::size_t n) {
    if (n == 1) {
      hefesto::ui::state(f.s.editor).interrupt_pending.store(true);
    }
  };
  f.answers.push_back(cmd::CommandResult::success(cmd::Value{"Route interrupted"}));
  f.s.write("/work/f.net", "h\na\nb\nc\nd\n");
  REQUIRE(f.s.run("mazeroute f.net").ok());
  CHECK(f.calls.size() == 3);
}

TEST_CASE("an interrupt ends mazeroute with magic-compat OFF",
          "[cap:scripting-auxiliary-tools][req:Netlist maze-routing script]") {
  // Q-SCRIPT-61 OFF: a user interrupt ends the file, whether the flag is
  // still pending or `iroute` counted it and cleared the flag (regression:
  // a best path found before the interrupt, `Route best before interrupt`,
  // used to let the file go on).
  for (const bool counted : {true, false}) {
    INFO("counted by iroute " << counted);
    FakeIroute f;
    f.s.project.compat.magic_compat = false;
    f.on_call = [&f, counted](std::size_t n) {
      if (n == 1 && counted) {
        ++f.s.editor.iroute.user_interrupts;
      } else if (n == 1) {
        hefesto::ui::state(f.s.editor).interrupt_pending.store(true);
      }
    };
    if (counted) {
      f.answers.push_back(cmd::CommandResult::success(cmd::Value{"Route best before interrupt"}));
    }
    f.s.write("/work/f.net", "h\na\nb\nc\nd\n");
    const auto r = f.s.run("mazeroute f.net");
    REQUIRE(r.ok());
    CHECK(f.calls.size() == 1);
    hefesto::ui::state(f.s.editor).interrupt_pending.store(false);
  }
}

TEST_CASE("regression: a route stopped by its timeout does not end mazeroute with magic-compat OFF",
          "[cap:scripting-auxiliary-tools][req:Netlist maze-routing script]") {
  // Q-SCRIPT-61 OFF: `-timeout 3` (or the search-memory limit) also answers
  // `Route interrupted`, but no interrupt is pending and none was counted,
  // so the next routes of the file run.
  FakeIroute f;
  f.s.project.compat.magic_compat = false;
  f.answers.push_back(cmd::CommandResult::success(cmd::Value{"Route interrupted"}));
  f.s.write("/work/f.net", "h\na\nb\nc\nd\n");
  REQUIRE(f.s.run("mazeroute f.net").ok());
  CHECK(f.calls.size() == 3);
}

TEST_CASE("mazeroute refuses a netlist file over 64 MiB",
          "[cap:scripting-auxiliary-tools][req:Netlist maze-routing script]") {
  // Q-SCRIPT-62 (standing rule, both settings): nothing is routed.
  for (const bool compat : {true, false}) {
    FakeIroute f;
    f.s.project.compat.magic_compat = compat;
    std::string text = "h\na\nb\n";
    text.resize(tools::kMaxNetFileBytes + 1, '\n');
    f.s.write("/work/big.net", text);
    const auto r = f.s.run("mazeroute big.net");
    REQUIRE(r.ok());
    CHECK(r.value.to_string() == "1");
    CHECK(tools::test::texts(r, "TOOLS-MAZE-003") ==
          std::vector<std::string>{"Netlist file big.net is larger than 67108864 bytes; nothing routed."});
    CHECK(f.calls.empty());
  }
  // A file of exactly the limit is read.
  FakeIroute f;
  std::string text = "h\na\nb\n";
  text.resize(tools::kMaxNetFileBytes, '\n');
  f.s.write("/work/edge.net", text);
  REQUIRE(f.s.run("mazeroute edge.net").ok());
  CHECK(f.calls.size() == 1);
}
