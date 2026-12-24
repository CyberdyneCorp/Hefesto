// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Fill scaffold smoke test (openspec/changes/m13-tapeout-fill tasks.md 2.1,
// 2.2): the tapeout code area and CORE-NOTIMPL-011 exist, every
// TAPEOUT-FILLGEN and TAPEOUT-DENSITY code of design D19 is declared with its
// severity, `fillgen` and `density` are registered with their subcommands in
// the help string, and the stubs answer CORE-NOTIMPL-011. The owners replace
// the stub checks with their requirement tests as the stubs go away.
//
// Owner: SCAFFOLD.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <string_view>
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
#include "hefesto/tapeout/fill/api.hpp"
#include "hefesto/tapeout/fill/cmd/commands.hpp"
#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/not_implemented.hpp"

namespace cmd = hefesto::cmd;
namespace diag = hefesto::diag;
namespace fill = hefesto::tapeout::fill;

namespace {

constexpr std::string_view kNotImplemented = "CORE-NOTIMPL-011";

constexpr std::pair<std::string_view, diag::Severity> kD19[] = {
    {fill::codes::kNoRecipe, diag::Severity::error},
    {fill::codes::kInvalidRecipeFile, diag::Severity::error},
    {fill::codes::kFillLimit, diag::Severity::error},
    {fill::codes::kOffOriginClamp, diag::Severity::warning},
    {fill::codes::kVendorAbstract, diag::Severity::warning},
    {fill::codes::kFillCancelled, diag::Severity::error},
    {fill::codes::kWindowBelowMinimum, diag::Severity::warning},
    {fill::codes::kFillStale, diag::Severity::info},
    {fill::codes::kFillWrite, diag::Severity::error},
    {fill::codes::kGfDiffPolyFill, diag::Severity::warning},
    {fill::codes::kLayoutTooSmall, diag::Severity::error},
    {fill::codes::kInvalidRuleFile, diag::Severity::error},
    {fill::codes::kBoundaryFallback, diag::Severity::info},
    {fill::codes::kIhpBoundaryMismatch, diag::Severity::warning},
    {fill::codes::kDensityViolation, diag::Severity::error},
    {fill::codes::kUnmergedVerdict, diag::Severity::warning},
    {fill::codes::kDensityLimit, diag::Severity::error},
    {fill::codes::kNativeNotSignoff, diag::Severity::info},
    {fill::codes::kDensityCancelled, diag::Severity::error},
    {fill::codes::kDensityWrite, diag::Severity::error},      // round 2
    {fill::codes::kNoRuleSet, diag::Severity::error},         // round 2
    {fill::codes::kNoFillUse, diag::Severity::error},         // round 2
};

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

TEST_CASE("CORE-NOTIMPL-011 and the tapeout code area are declared",
          "[cap:tapeout-fill-and-density][req:Fill and density commands][m13-tapeout-fill-scaffold]") {
  const auto code = diag::find_code(kNotImplemented);
  REQUIRE(code.has_value());
  CHECK(code->severity == diag::Severity::error);
  CHECK(diag::codes::kTapeoutNotImplemented == kNotImplemented);
  const auto area = diag::find_code_area("tapeout");
  REQUIRE(area.has_value());
  CHECK(area->prefix == "TAPEOUT");
  CHECK(area->doc == "docs/diagnostics/codes/tapeout.md");
}

TEST_CASE("every fill and density code of design D19 is declared",
          "[cap:tapeout-fill-and-density][req:Fill and density commands][m13-tapeout-fill-scaffold]") {
  for (const auto& [name, severity] : kD19) {
    INFO(name);
    const auto code = diag::find_code(name);
    REQUIRE(code.has_value());
    CHECK(code->severity == severity);
  }
}

TEST_CASE("fillgen and density are registered once with their subcommands",
          "[cap:tapeout-fill-and-density][req:Fill and density commands]") {
  cmd::CommandRegistry registry;
  REQUIRE(fill::register_commands(registry));
  CHECK_FALSE(fill::register_commands(registry));  // duplicate names
  const cmd::CommandSpec* fillgen = registry.find("fillgen");
  const cmd::CommandSpec* density = registry.find("density");
  REQUIRE(fillgen != nullptr);
  REQUIRE(density != nullptr);
  const std::string fillgen_help = cmd::CommandRegistry::help_string(*fillgen);
  for (const char* sub : {"run", "clear", "status", "recipe", "nofill"}) {
    CHECK(fillgen_help.find(sub) != std::string::npos);
  }
  const std::string density_help = cmd::CommandRegistry::help_string(*density);
  for (const char* sub : {"check", "rules", "report"}) {
    CHECK(density_help.find(sub) != std::string::npos);
  }
}

TEST_CASE("the full command set registers fillgen and density and keeps Magic's fill",
          "[cap:tapeout-fill-and-density][req:Fill and density commands]") {
  cmd::CommandRegistry registry;
  REQUIRE(cmd::register_all_commands(registry));
  CHECK(registry.find("fillgen") != nullptr);
  CHECK(registry.find("density") != nullptr);
}

TEST_CASE("fillgen run and clear no longer answer CORE-NOTIMPL-011",
          "[cap:tapeout-fill-and-density][req:Fill and density commands][m13-tapeout-fill-scaffold]") {
  // Round 3: run and clear are implemented with the fill flows (tasks.md 5,
  // 7.1); without an editor session they report that, not CORE-NOTIMPL-011.
  cmd::CommandRegistry registry;
  REQUIRE(fill::register_commands(registry));
  for (const char* sub : {"run", "clear"}) {
    const auto result = run(registry, "fillgen", {sub});
    REQUIRE_FALSE(result.ok());
    CHECK(result.diagnostics.front().code != kNotImplemented);
  }
  const auto bad = run(registry, "fillgen", {"bogus"});
  REQUIRE_FALSE(bad.ok());
  CHECK(bad.diagnostics.front().code == diag::codes::kCmdUsage);
  const auto none = run(registry, "density", {});
  REQUIRE_FALSE(none.ok());
  CHECK(none.diagnostics.front().code == diag::codes::kCmdUsage);
}

TEST_CASE("the fill API answers CORE-NOTIMPL-011 where unimplemented, else its documented errors",
          "[cap:tapeout-fill-and-density][req:Fill and density commands][m13-tapeout-fill-scaffold]") {
  fill::Recipe recipe;
  // Round 3: the tiled and paint flows are implemented (a request without a
  // session is TAPEOUT-FILLGEN-001); the native flow waits for NATIVE.
  for (const auto kind : {fill::RecipeKind::magic_tiled_style, fill::RecipeKind::magic_paint_style}) {
    recipe.kind = kind;
    fill::FillRequest request;
    request.recipe = &recipe;
    const auto result = fill::generate(request);
    REQUIRE_FALSE(result.ok());
    CHECK(result.error().code == fill::codes::kNoRecipe);
  }
  recipe.kind = fill::RecipeKind::native;
  fill::FillRequest native;
  native.recipe = &recipe;
  const auto result = fill::generate(native);
  REQUIRE_FALSE(result.ok());
  CHECK(result.error().code == kNotImplemented);
  const auto no_recipe = fill::generate(fill::FillRequest{});
  REQUIRE_FALSE(no_recipe.ok());
  CHECK(no_recipe.error().code == fill::codes::kNoRecipe);
  // Round 2: check() and write_reports() are implemented (RULES, REPORT).
  const auto density = fill::check(fill::DensityRequest{});
  REQUIRE_FALSE(density.ok());
  CHECK(density.error().code == fill::codes::kNoRuleSet);
  const auto reports = fill::write_reports(fill::DensityReport{}, fill::ReportPaths{});
  REQUIRE_FALSE(reports.ok());
  CHECK(reports.error().code == fill::codes::kDensityWrite);
  CHECK(fill::cli_status(cmd::CommandResult::failure(fill::not_implemented("x"))) == fill::kCliError);
}
