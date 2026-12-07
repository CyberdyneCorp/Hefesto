// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The plugin command handler: argument checks before the call, one undo
// group with rollback, results and the canonical log line (capability
// plugin-api, requirements "Plugin commands in the command API", "Plugin
// command arguments and results", "Plugin input limits"; Q-PLUGIN-12,
// -13, -16). Owner: CMD (m13-plugins tasks 8.2-8.4).

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <string>

#include "bridge/plugin_session.hpp"
#include "hefesto/plugin/bridge/codes.hpp"
#include "hefesto/plugin/bridge/result.hpp"

namespace {

using hefesto::cmd::CommandContext;
using hefesto::cmd::Value;
using hefesto::plugin::bridge::ArgList;
using hefesto::plugin::bridge::ArgSpec;
using hefesto::plugin::bridge::ArgType;
using hefesto::plugin::bridge::CommandDesc;
using hefesto::plugin::bridge::PluginReply;
using hefesto::plugin::bridge::RunStatus;
using hefesto::plugin::test::has_code;
using hefesto::plugin::test::PluginSession;
using hefesto::plugin::test::reply_error;
using hefesto::plugin::test::reply_ok;
namespace bridge = hefesto::plugin::bridge;
namespace codes = hefesto::plugin::bridge::codes;

/// `viafix::stitch -pitch <double default 0.34> -layer <layer> [-count <int default 40>]`.
CommandDesc stitch_desc() {
  CommandDesc desc;
  desc.prefix = "viafix";
  desc.name = "stitch";
  desc.mutates = true;
  desc.schema.args = {ArgSpec{"pitch", ArgType::real, false, std::string{"0.34"}, {}},
                      ArgSpec{"layer", ArgType::layer, true, std::nullopt, {}},
                      ArgSpec{"count", ArgType::integer, false, std::string{"40"}, {}}};
  return desc;
}

/// A stitch handler painting `count` 10x10 squares, then answering `status`.
bridge::PluginInvoke stitch(PluginSession& s, int* calls, int fail_after = -1) {
  return [&s, calls, fail_after](const ArgList& args, CommandContext&) -> PluginReply {
    ++*calls;
    const auto count = std::get<std::int64_t>(args[2]->data);
    const auto& layer = std::get<std::string>(args[1]->data);
    for (std::int64_t i = 0; i < count; ++i) {
      if (i == fail_after) {
        return reply_error(-2);  // HF_E_INTERNAL
      }
      const std::string x0 = std::to_string(i * 20) + "i";
      const std::string x1 = std::to_string(i * 20 + 10) + "i";
      REQUIRE(bridge::run_command(s.session(), "box values " + x0 + " 0i " + x1 + " 10i").status == RunStatus::ok);
      REQUIRE(bridge::run_command(s.session(), "paint " + layer).status == RunStatus::ok);
    }
    if (fail_after >= 0) {
      return reply_error(-2);
    }
    return reply_ok();
  };
}

}  // namespace

TEST_CASE("Argument type checked by the host", "[cap:plugin-api][req:Plugin commands in the command API]") {
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  s.edit_new("inv");
  int calls = 0;
  s.add(stitch_desc(), stitch(s, &calls));
  const auto r = s.run("viafix::stitch -pitch abc -layer metal1");
  CHECK_FALSE(r.ok());
  CHECK(has_code(r, codes::kBadArgument));
  CHECK(calls == 0);
}

TEST_CASE("Repeated argument fails before the handler", "[cap:plugin-api][req:Plugin command arguments and results]") {
  PluginSession s;
  s.edit_new("inv");
  int calls = 0;
  s.add(stitch_desc(), stitch(s, &calls));
  const auto r = s.run("viafix::stitch -layer metal1 -layer metal2");
  CHECK(has_code(r, codes::kBadArgument));
  CHECK(r.diagnostics.back().text.find("-layer") != std::string::npos);
  CHECK(calls == 0);
}

TEST_CASE("Defaulted argument is logged", "[cap:plugin-api][req:Plugin command arguments and results]") {
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  s.edit_new("inv");
  int calls = 0;
  CommandDesc desc = stitch_desc();
  desc.schema.args.pop_back();  // pitch, layer
  s.add(desc, [&calls](const ArgList&, CommandContext&) {
    ++calls;
    return reply_ok();
  });
  s.ok("viafix::stitch -layer metal1");
  CHECK(calls == 1);
  CHECK(s.log().history().back() == "viafix::stitch -pitch 0.34 -layer metal1");
  // Given in another order, logged in schema order with values quoted.
  s.ok("viafix::stitch -layer m1 -pitch 2");
  CHECK(s.log().history().back() == "viafix::stitch -pitch 2.0 -layer metal1");
}

TEST_CASE("Commands a plugin runs are not replayed twice", "[cap:plugin-api][req:Plugin command arguments and results]") {
  // Regression: the nested `box`/`paint` a plugin runs through run_command
  // were written to the history after the plugin's own canonical line, so a
  // replayed history ran the work twice.
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  s.edit_new("inv");
  int calls = 0;
  s.add(stitch_desc(), stitch(s, &calls));
  const auto before = s.log().history().size();
  s.ok("viafix::stitch -layer metal1 -count 2");
  CHECK(calls == 1);
  const auto history = s.log().history();
  REQUIRE(history.size() == before + 1);
  CHECK(history.back() == "viafix::stitch -pitch 0.34 -layer metal1 -count 2");
}

TEST_CASE("Double result", "[cap:plugin-api][req:Plugin command arguments and results]") {
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  CommandDesc desc{"viafix", "two", "", "", false, {}};
  s.add(desc, [](const ArgList&, CommandContext&) { return reply_ok(Value{2.0}); });
  CHECK(s.script("viafix::two") == "2.0");
  CHECK(bridge::format_result(Value{0.1}) == "0.1");
  CHECK(bridge::format_result(Value{1e21}) == "1e+21");
  CHECK(bridge::format_result(Value{}).empty());
  CHECK(bridge::format_result(Value{std::int64_t{-7}}) == "-7");
}

TEST_CASE("List results use Tcl quoting", "[cap:plugin-api][req:Plugin command arguments and results]") {
  PluginSession s;
  CommandDesc desc{"viafix", "items", "", "", false, {}};
  const Value list{Value::List{Value{"a b"}, Value{std::int64_t{3}}, Value{1.0}, Value{""}, Value{"{"}}};
  s.add(desc, [list](const ArgList&, CommandContext&) { return reply_ok(list); });
  const auto text = s.script("viafix::items");
  REQUIRE(text);
  CHECK(*text == bridge::format_result(list));
  CHECK(s.script("llength [viafix::items]") == "5");
  CHECK(s.script("lindex [viafix::items] 0") == "a b");
  CHECK(s.script("lindex [viafix::items] 4") == "{");
}

TEST_CASE("Abbreviated names never match plugin commands", "[cap:plugin-api][req:Plugin commands in the command API]") {
  PluginSession s;
  s.edit_new("inv");
  int calls = 0;
  s.add(stitch_desc(), stitch(s, &calls));
  s.dispatcher().set_typed_abbreviations(true);
  for (const auto origin : {hefesto::cmd::Origin::script, hefesto::cmd::Origin::gui}) {
    const auto r = s.run("viafix::st -layer metal1", origin);
    CHECK_FALSE(r.ok());
  }
  CHECK(calls == 0);
  CHECK(s.run("viafix::stitch -layer metal1 -count 1", hefesto::cmd::Origin::gui).ok());
  CHECK(calls == 1);
}

TEST_CASE("Plugin command is one undo step", "[cap:plugin-api][req:Plugin commands in the command API]") {
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  s.edit_new("inv");
  const std::string before = s.paint("inv");
  int calls = 0;
  s.add(stitch_desc(), stitch(s, &calls));
  s.ok("viafix::stitch -layer metal1");
  CHECK(calls == 1);
  CHECK(s.paint("inv") != before);
  s.ok("undo");
  CHECK(s.paint("inv") == before);  // all 40 paints undone together
  s.ok("redo");
  CHECK(s.paint("inv").find("780 0 790 10;") != std::string::npos);
}

TEST_CASE("Failure rolls back", "[cap:plugin-api][req:Plugin commands in the command API]") {
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  s.edit_new("inv");
  s.ok("box values 0i 100i 10i 110i; paint metal2");
  const std::string m1 = s.paint("inv");
  const std::string m2 = s.paint("inv", "metal2");
  const std::size_t steps = s.editor().undo.step_count();
  const std::size_t position = s.editor().undo.position();
  int calls = 0;
  s.add(stitch_desc(), stitch(s, &calls, 3));  // paints 3 rectangles, then HF_E_INTERNAL
  const auto r = s.run("viafix::stitch -layer metal1");
  CHECK(calls == 1);
  CHECK_FALSE(r.ok());
  CHECK(r.raises);
  CHECK(has_code(r, codes::kCommandFailed));
  CHECK(s.paint("inv") == m1);
  CHECK(s.paint("inv", "metal2") == m2);
  CHECK(s.editor().undo.position() == position);
  CHECK(s.editor().undo.step_count() == steps);  // no redo entry left
  // The script caller receives an error.
  CHECK_FALSE(s.script("viafix::stitch -layer metal1").has_value());
}

TEST_CASE("Results are capped", "[cap:plugin-api][req:Plugin input limits]") {
  // This layer reads no magic-compat setting, so one run covers both modes; the session-level
  // tests run the same caps in each mode.
  bridge::ResultBudget elements;
  for (std::size_t i = 0; i < bridge::kMaxResultElements; ++i) {
    REQUIRE(elements.take_element(0));
  }
  CHECK_FALSE(elements.take_element(0));  // the 1 000 001st element
  bridge::ResultBudget bytes;
  CHECK(bytes.take_bytes(bridge::kMaxResultBytes));
  CHECK_FALSE(bytes.take_bytes(1));
}

TEST_CASE("A result past its cap fails and rolls back", "[cap:plugin-api][req:Plugin input limits]") {
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  s.edit_new("inv");
  const std::string before = s.paint("inv");
  CommandDesc desc = stitch_desc();
  s.add(desc, [&s](const ArgList&, CommandContext&) {
    REQUIRE(bridge::run_command(s.session(), "box values 0i 0i 10i 10i").status == RunStatus::ok);
    REQUIRE(bridge::run_command(s.session(), "paint metal1").status == RunStatus::ok);
    PluginReply r = reply_ok();
    r.value = bridge::result_too_large("viafix::stitch");
    return r;
  });
  const auto r = s.run("viafix::stitch -layer metal1");
  CHECK(has_code(r, codes::kResultTooLarge));
  CHECK(s.paint("inv") == before);
}

TEST_CASE("Logged coordinates replay under other units", "[cap:plugin-api][req:Plugin command arguments and results]") {
  // Regression: a coord was logged as a bare number of internal units,
  // which a replay read in the default unit (lambda).
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  s.edit_new("inv");
  s.ok("scalegrid 1 2");  // 1 lambda = 2 internal units
  std::vector<std::int64_t> seen;
  CommandDesc desc{"viafix", "at", "", "", false, {}};
  desc.schema.args = {ArgSpec{"x", ArgType::coord, true, std::nullopt, {}}};
  s.add(desc, [&seen](const ArgList& args, CommandContext&) {
    seen.push_back(std::get<std::int64_t>(args[0]->data));
    return reply_ok();
  });
  s.ok("viafix::at -x 10");  // 10 lambda
  const std::string logged = s.log().history().back();
  CHECK(logged == "viafix::at -x 20i");
  s.ok(logged);
  REQUIRE(seen.size() == 2);
  CHECK(seen[0] == 20);
  CHECK(seen[1] == 20);
}

TEST_CASE("A plugin command cannot undo a user step", "[cap:plugin-api][req:Plugin commands in the command API]") {
  // Regression: `undo` is a mutate-class command, so a plugin could run it
  // inside its own command; the position fell below the command's mark, the
  // rollback of a later failure did nothing, and the user's step was lost.
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  s.edit_new("inv");
  s.ok("box values 0i 100i 10i 110i; paint metal2");  // the user's step
  const std::string m1 = s.paint("inv");
  const std::string m2 = s.paint("inv", "metal2");
  const std::size_t position = s.editor().undo.position();
  RunStatus undo_status = RunStatus::ok;
  RunStatus redo_status = RunStatus::ok;
  bool undo_code = false;
  CommandDesc desc{"viafix", "rewind", "", "", true, {}};
  s.add(desc, [&](const ArgList&, CommandContext&) -> PluginReply {
    const bridge::RunOutcome undo = bridge::run_command(s.session(), "undo");
    undo_status = undo.status;
    undo_code = has_code(undo.result, "PLUGIN-SEC-001");
    redo_status = bridge::run_command(s.session(), "redo").status;
    REQUIRE(bridge::run_command(s.session(), "box values 0i 0i 10i 10i").status == RunStatus::ok);
    REQUIRE(bridge::run_command(s.session(), "paint metal1").status == RunStatus::ok);
    return reply_error(-2);  // HF_E_INTERNAL
  });
  const auto r = s.run("viafix::rewind");
  CHECK_FALSE(r.ok());
  CHECK(undo_status == RunStatus::denied);
  CHECK(undo_code);
  CHECK(redo_status == RunStatus::denied);
  CHECK(s.paint("inv") == m1);
  CHECK(s.paint("inv", "metal2") == m2);  // the user's step is still there
  CHECK(s.editor().undo.position() == position);
  // Outside a plugin callback the user's own undo still works.
  s.ok("undo");
  CHECK(s.paint("inv", "metal2").empty());
}

TEST_CASE("A failure after a history clear says the edits stay", "[cap:plugin-api][req:Plugin commands in the command API]") {
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  s.edit_new("inv");
  CommandDesc desc{"viafix", "clear", "", "", true, {}};
  s.add(desc, [&s](const ArgList&, CommandContext&) -> PluginReply {
    REQUIRE(bridge::run_command(s.session(), "box values 0i 0i 10i 10i").status == RunStatus::ok);
    REQUIRE(bridge::run_command(s.session(), "paint metal1").status == RunStatus::ok);
    s.editor().undo.clear();  // what a nested `load` of another cell does
    return reply_error(-2);
  });
  const auto r = s.run("viafix::clear");
  REQUIRE_FALSE(r.ok());
  bool said = false;
  for (const auto& d : r.diagnostics) {
    said = said || (d.code == codes::kCommandFailed && d.text.find("could not be undone") != std::string::npos);
  }
  CHECK(said);
}

TEST_CASE("A plugin-origin command outside a plugin callback is logged", "[cap:plugin-api][req:Threading rules]") {
  // Regression: the command log dropped every Origin::plugin command, which
  // would also drop a posted command (Scenario "Posted command"); only the
  // commands nested in a plugin command's run_command are left out.
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  s.edit_new("inv");
  const auto before = s.log().history().size();
  const hefesto::cmd::Invocation posted{"box", {"values", "0i", "0i", "1i", "1i"}, hefesto::cmd::Origin::plugin, std::nullopt};
  REQUIRE(s.dispatcher().execute(posted).ok());
  REQUIRE(s.log().history().size() == before + 1);
  CHECK(s.log().history().back().find("box values") != std::string::npos);
  CHECK(bridge::run_command(s.session(), "box values 0i 0i 2i 2i").status == RunStatus::ok);
  CHECK(s.log().history().size() == before + 1);  // run_command: replayed by the plugin's own line
}
