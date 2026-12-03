// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M13 sign-off scaffold (openspec/changes/m13-tapeout-signoff tasks.md
// 2.1): the tapeout code area and CORE-NOTIMPL-011 exist, `signoff` is
// registered with every subcommand answering CORE-NOTIMPL-011, and the
// area-contract stubs answer CORE-NOTIMPL-011 or their documented values.
// The owners replace these checks with their requirement tests as the
// stubs go away.
//
// Owner: SCAFFOLD.

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/gds/stream/io.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/tapeout/signoff/not_implemented.hpp"
#include "hefesto/tapeout/signoff/cmd/command.hpp"
#include "hefesto/tapeout/signoff/klayout/klayout.hpp"
#include "hefesto/tapeout/signoff/layers/layers.hpp"
#include "hefesto/tapeout/signoff/providers/provider.hpp"
#include "hefesto/tapeout/signoff/view/panel_model.hpp"
#include "hefesto/tapeout/signoff/waivers/waivers.hpp"
#include "hefesto/tapeout/signoff/xml/pull_reader.hpp"

namespace cmd = hefesto::cmd;
namespace diag = hefesto::diag;
namespace platform = hefesto::platform;
namespace so = hefesto::tapeout::signoff;

namespace {

constexpr std::string_view kNotImplemented = "CORE-NOTIMPL-011";

cmd::Invocation signoff(std::vector<std::string> args) {
  cmd::Invocation invocation;
  invocation.name = "signoff";
  invocation.args = std::move(args);
  return invocation;
}

template <typename T>
bool is_not_implemented(const diag::Outcome<T>& outcome) {
  return !outcome.ok() && outcome.error().code == kNotImplemented;
}

}  // namespace

TEST_CASE("CORE-NOTIMPL-011 and the tapeout code area are declared", "[m13-tapeout-signoff-scaffold]") {
  const auto code = diag::find_code(kNotImplemented);
  REQUIRE(code.has_value());
  CHECK(code->severity == diag::Severity::error);
  CHECK(diag::codes::kTapeoutNotImplemented == kNotImplemented);
  CHECK(hefesto::tapeout::signoff::not_implemented("x").code == kNotImplemented);
  CHECK(hefesto::tapeout::signoff::not_implemented("x").text == "not implemented yet: x");
  const auto area = diag::find_code_area("tapeout");
  REQUIRE(area.has_value());
  CHECK(area->prefix == "TAPEOUT");
  CHECK(area->doc == "docs/diagnostics/codes/tapeout.md");
  for (const auto& info : area->codes) {
    CHECK(std::string_view{info.code}.starts_with("TAPEOUT-"));
  }
}

TEST_CASE("the sign-off code ranges hold MODEL and REPORT codes", "[m13-tapeout-signoff-scaffold]") {
  CHECK(diag::find_code("TAPEOUT-SIGNOFF-001").has_value());
  CHECK(diag::find_code("TAPEOUT-SIGNOFF-550").has_value());
}

TEST_CASE("signoff is registered once with every Q-TAPEOUT-67 subcommand stubbed",
          "[m13-tapeout-signoff-scaffold][cap:tapeout-signoff-checklist][req:Sign-off command and headless mode]") {
  platform::PortableServices services{platform::PortableOptions{{}, {}, true, true}};
  hefesto::settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::CommandRegistry registry;
  REQUIRE(so::register_signoff_command(registry));
  CHECK_FALSE(so::register_signoff_command(registry));  // duplicate
  REQUIRE(registry.find("signoff") != nullptr);
  cmd::Dispatcher dispatcher{registry, services.view(), project, script};
  const auto first_code = [](const cmd::CommandResult& result) {
    return result.diagnostics.empty() ? std::string{} : result.diagnostics.front().code;
  };
  for (const auto sub : so::kSignoffSubcommands) {
    INFO(sub);
    const cmd::CommandResult result = dispatcher.execute(signoff({std::string{sub}}));
    CHECK_FALSE(result.ok());
    CHECK(first_code(result) == kNotImplemented);
  }
  const cmd::CommandResult usage = dispatcher.execute(signoff({}));
  CHECK_FALSE(usage.ok());
  CHECK(first_code(usage) == diag::codes::kCmdUsage);
}

TEST_CASE("the full command set registers signoff", "[m13-tapeout-signoff-scaffold]") {
  cmd::CommandRegistry registry;
  REQUIRE(cmd::register_all_commands(registry));
  CHECK(registry.find("signoff") != nullptr);
}

TEST_CASE("the sign-off area-contract stubs answer CORE-NOTIMPL-011 or their documented values",
          "[m13-tapeout-signoff-scaffold]") {
  hefesto::gds::MemorySource empty{{}};
  CHECK(is_not_implemented(so::read_lyp(empty)));
  CHECK(so::grid_for("sky130") == 5);
  CHECK(so::grid_for("gf180mcu") == 5);
  CHECK(so::grid_for("ihp-sg13g2") == 5);
  CHECK(so::grid_for("sg13cmos5l") == 5);
  CHECK_FALSE(so::grid_for("scmos").has_value());

  so::xml::PullReader reader{"<a/>"};
  CHECK(is_not_implemented(reader.next()));

  CHECK(is_not_implemented(so::read_lyrdb(empty)));
  CHECK(is_not_implemented(so::build_deck_invocation(so::DeckSpec{}, so::RunPaths{}, "top")));
  CHECK(so::match_attached(so::ReportDb{}, std::nullopt, std::nullopt, so::RunResult{}).match ==
        so::AttachMatch::refused);

  so::ProviderRegistry providers;
  CHECK(is_not_implemented(so::register_builtin_providers(providers)));
  CHECK(providers.density() == nullptr);
  CHECK(providers.lvs() == nullptr);

  CHECK(is_not_implemented(so::WaiverStore::load(empty)));
  so::WaiverEvaluation waivers;
  waivers.covered = {"magic-drc"};
  CHECK(waivers.covers("magic-drc"));
  CHECK_FALSE(waivers.covers("boundary"));

  const so::SignoffPanelModel panel;
  CHECK(panel.rows().empty());
  CHECK_FALSE(panel.banner().has_value());
}
