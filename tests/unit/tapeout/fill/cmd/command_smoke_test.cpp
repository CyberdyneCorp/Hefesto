// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Smoke test of the `fillgen` and `density` scaffold commands (tasks.md 2.2;
// Q-TAPEOUT-44): both are registered once, by the full command set too,
// their help strings list the subcommands, every known subcommand answers
// CORE-NOTIMPL-011, a missing or unknown one is a usage error, and the
// headless entry points return the error status. COMMANDS replaces the
// stub checks with its command tests (tasks.md 9.1, 9.2).
//
// Owner: SCAFFOLD (until COMMANDS takes cmd/ over).

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <utility>
#include <vector>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/tapeout/fill/cmd/commands.hpp"

namespace cmd = hefesto::cmd;
namespace diag = hefesto::diag;
namespace fill = hefesto::tapeout::fill;

namespace {

constexpr std::string_view kNotImplemented = "CORE-NOTIMPL-011";

// Runs `name args...` through a dispatcher over `registry` with an editor session.
cmd::CommandResult run(const cmd::CommandRegistry& registry, std::string name, std::vector<std::string> args) {
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, true, true}};
  hefesto::settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  hefesto::editor::EditorState state;
  cmd::Dispatcher dispatcher{registry, services.view(), project, script};
  dispatcher.set_editor(&state);
  cmd::Invocation invocation;
  invocation.name = std::move(name);
  invocation.args = std::move(args);
  return dispatcher.execute(invocation);
}

}  // namespace

TEST_CASE("fillgen and density are registered once and help lists their subcommands",
          "[cap:tapeout-fill-and-density][req:Fill and density commands][m13-tapeout-fill-scaffold]") {
  cmd::CommandRegistry registry;
  REQUIRE(fill::register_commands(registry));
  CHECK_FALSE(fill::register_commands(registry));  // duplicate names
  const cmd::CommandSpec* fillgen = registry.find("fillgen");
  const cmd::CommandSpec* density = registry.find("density");
  REQUIRE(fillgen != nullptr);
  REQUIRE(density != nullptr);
  const std::string fillgen_help = cmd::CommandRegistry::help_string(*fillgen);
  for (const char* sub : {"run", "clear", "status", "recipe", "nofill"}) {
    INFO(sub);
    CHECK(fillgen_help.find(sub) != std::string::npos);
  }
  const std::string density_help = cmd::CommandRegistry::help_string(*density);
  for (const char* sub : {"check", "rules", "report"}) {
    INFO(sub);
    CHECK(density_help.find(sub) != std::string::npos);
  }
}

TEST_CASE("the full command set registers fillgen and density",
          "[cap:tapeout-fill-and-density][req:Fill and density commands][m13-tapeout-fill-scaffold]") {
  cmd::CommandRegistry registry;
  REQUIRE(cmd::register_all_commands(registry));
  CHECK(registry.find("fillgen") != nullptr);
  CHECK(registry.find("density") != nullptr);
}

TEST_CASE("the fill command stubs answer CORE-NOTIMPL-011",
          "[cap:tapeout-fill-and-density][req:Fill and density commands][m13-tapeout-fill-scaffold]") {
  cmd::CommandRegistry registry;
  REQUIRE(fill::register_commands(registry));
  for (const char* sub : {"run", "clear", "status", "recipe", "nofill"}) {
    INFO(sub);
    const auto result = run(registry, "fillgen", {sub});
    REQUIRE_FALSE(result.ok());
    CHECK(result.diagnostics.front().code == kNotImplemented);
  }
  for (const char* sub : {"check", "rules", "report"}) {
    INFO(sub);
    const auto result = run(registry, "density", {sub});
    REQUIRE_FALSE(result.ok());
    CHECK(result.diagnostics.front().code == kNotImplemented);
  }
}

TEST_CASE("a missing or unknown fill subcommand is a usage error",
          "[cap:tapeout-fill-and-density][req:Fill and density commands][m13-tapeout-fill-scaffold]") {
  cmd::CommandRegistry registry;
  REQUIRE(fill::register_commands(registry));
  const auto bad = run(registry, "fillgen", {"bogus"});
  REQUIRE_FALSE(bad.ok());
  CHECK(bad.diagnostics.front().code == diag::codes::kCmdUsage);
  const auto none = run(registry, "density", {});
  REQUIRE_FALSE(none.ok());
  CHECK(none.diagnostics.front().code == diag::codes::kCmdUsage);
}

TEST_CASE("the headless fill and density stubs exit with the error status",
          "[cap:tapeout-fill-and-density][req:Fill and density commands][m13-tapeout-fill-scaffold]") {
  CHECK(fill::kCliPass == 0);
  CHECK(fill::kCliRuleFailure == 10);
  CHECK(fill::kCliError == 1);
  CHECK(fill::run_cli_fill(fill::CliFillOptions{}) == fill::kCliError);
  CHECK(fill::run_cli_density(fill::CliDensityOptions{}) == fill::kCliError);
}
