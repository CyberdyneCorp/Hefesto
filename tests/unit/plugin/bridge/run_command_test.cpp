// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `run_command` from plugins: the command thread, nesting and the
// per-callback command budget (capability plugin-api, requirements
// "Command thread identity", "Threading rules", "Plugin input limits";
// Q-PLUGIN-11, Q-PLUGIN-16). Owner: CMD (m13-plugins tasks 8.1, 8.4).

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <string>
#include <thread>

#include "bridge/plugin_session.hpp"
#include "hefesto/plugin/bridge/codes.hpp"

namespace {

using hefesto::cmd::CommandContext;
using hefesto::plugin::bridge::ArgList;
using hefesto::plugin::bridge::CommandDesc;
using hefesto::plugin::bridge::PluginReply;
using hefesto::plugin::bridge::RunOutcome;
using hefesto::plugin::bridge::RunStatus;
using hefesto::plugin::test::has_code;
using hefesto::plugin::test::PluginSession;
using hefesto::plugin::test::reply_error;
using hefesto::plugin::test::reply_ok;
namespace bridge = hefesto::plugin::bridge;
namespace codes = hefesto::plugin::bridge::codes;

}  // namespace

TEST_CASE("Wrong thread checked against the dispatcher", "[cap:plugin-api][req:Command thread identity]") {
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};  // the dispatcher runs on this (the main) thread
  s.edit_new("inv");
  const auto commands = s.log().history().size();
  RunOutcome outcome;
  std::thread plugin_thread{[&] { outcome = bridge::run_command(s.session(), "box values 0i 0i 10i 10i"); }};
  plugin_thread.join();
  CHECK(outcome.status == RunStatus::wrong_thread);
  CHECK(has_code(outcome.result, codes::kWrongThread));
  CHECK(s.log().history().size() == commands);  // no command ran
  CHECK(bridge::run_command(s.session(), "box values 0i 0i 10i 10i").status == RunStatus::ok);
}

TEST_CASE("Mutation from a background check", "[cap:plugin-api][req:Threading rules]") {
  // Before checks exist (R3), a thread the plugin created stands in for
  // the check's worker.
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  s.edit_new("inv");
  s.ok("box values 0i 0i 10i 10i");
  const std::string before = s.paint("inv");
  RunOutcome outcome;
  std::thread worker{[&] { outcome = bridge::run_command(s.session(), "paint m1"); }};
  worker.join();
  CHECK(outcome.status == RunStatus::wrong_thread);
  CHECK(s.paint("inv") == before);
}

TEST_CASE("Nesting is limited to 16 levels", "[cap:plugin-api][req:Threading rules]") {
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  int deepest = 0;
  RunStatus refused = RunStatus::ok;
  CommandDesc desc{"nest", "down", "", "", false, {}};
  s.add(desc, [&](const ArgList&, CommandContext&) -> PluginReply {
    deepest = std::max(deepest, s.session().depth());
    const RunOutcome inner = bridge::run_command(s.session(), "nest::down");
    if (inner.status == RunStatus::recursion) {
      refused = inner.status;
      return reply_ok();
    }
    return inner.status == RunStatus::ok ? reply_ok() : reply_error(-7);
  });
  s.ok("nest::down");
  CHECK(deepest == 16);  // 16 nested run_command levels ran
  CHECK(refused == RunStatus::recursion);  // the 17th was refused
}

TEST_CASE("run_command takes one known command", "[cap:plugin-api][req:Threading rules]") {
  PluginSession s;
  CHECK(bridge::run_command(s.session(), "").status == RunStatus::refused);
  CHECK(bridge::run_command(s.session(), "box; box").status == RunStatus::refused);
  CHECK(bridge::run_command(s.session(), "nosuchcommand").status == RunStatus::not_found);
  const auto refusal = [](const hefesto::cmd::Invocation& inv) {
    hefesto::plugin::bridge::ClassVerdict verdict;
    if (inv.name == "quit") {
      verdict.refusal = hefesto::diag::make("PLUGIN-SEC-001", "quit is denied");
    }
    return verdict;
  };
  CHECK(bridge::run_command(s.session(), "quit", refusal).status == RunStatus::denied);
  hefesto::plugin::bridge::Session detached;
  CHECK(bridge::run_command(detached, "box").status == RunStatus::wrong_thread);
}

TEST_CASE("Commands run by one callback are capped", "[cap:plugin-api][req:Plugin input limits]") {
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  s.edit_new("inv");
  RunStatus at_cap = RunStatus::failed;
  RunStatus past_cap = RunStatus::ok;
  CommandDesc desc{"busy", "run", "", "", false, {}};
  s.add(desc, [&](const ArgList&, CommandContext&) {
    // Take 999 999 commands from this callback's budget without running
    // them, then run the 1 000 000th and the 1 000 001st.
    for (std::uint64_t i = 1; i < bridge::kMaxCommandsPerCallback; ++i) {
      REQUIRE(s.session().take_command());
    }
    at_cap = bridge::run_command(s.session(), "box values 0i 0i 1i 1i").status;
    const RunOutcome past = bridge::run_command(s.session(), "box values 0i 0i 2i 2i");
    past_cap = past.status;
    CHECK(has_code(past.result, codes::kTooManyCommands));
    return reply_ok();
  });
  s.ok("busy::run");
  CHECK(at_cap == RunStatus::ok);
  CHECK(past_cap == RunStatus::limit);
  // A new callback starts from 0.
  CHECK(s.session().commands_taken() == 0);
}
