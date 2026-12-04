// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Opt-in, grant and start checks (agent-mcp-server "Disabled by default,
// per-project opt-in", "Tool classes and allowlist", "Confidential
// projects"; Q-AGENT-5, -11, -12, -28) and the hook H2 setting names.

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "hefesto/app/settings_layers.hpp"
#include "hefesto/app/settings_stack.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/safety/optin.hpp"
#include "hefesto/platform/file_system.hpp"
#include "mcp_test_dir.hpp"

namespace app = hefesto::app;
namespace safety = hefesto::mcp::safety;
namespace codes = hefesto::mcp::codes;
using hefesto::mcp::tools::ToolClass;
using L = app::SettingLayer;

namespace {

const hefesto::platform::Path kProject{"/work/p"};

safety::OptIn enabled(std::set<ToolClass> classes) {
  safety::OptIn o;
  o.enabled = true;
  o.classes = std::move(classes);
  return o;
}

app::SettingsStack user_optin(const safety::OptIn& optin) {
  app::SettingsStack stack;
  app::install_builtin_defaults(stack);
  stack.set(L::user, app::kMcpOptins, safety::with_optin("", kProject.generic_string(), optin));
  return stack;
}

}  // namespace

TEST_CASE("MCP setting names of hook H2", "[cap:agent-mcp-server][req:Disabled by default, per-project opt-in]") {
  CHECK(app::kMcpDisabled == "mcp-disabled");
  CHECK(app::kMcpAllowedClasses == "mcp-allowed-classes");
  CHECK(app::kConfidential == "confidential");
  CHECK(app::kMcpOptins == "mcp-optins");
  CHECK(app::kMcpAuditRetentionDays == "mcp-audit-retention-days");
  app::SettingsStack stack;
  app::install_builtin_defaults(stack);
  CHECK(stack.effective(app::kMcpAuditRetentionDays)->value == "90");
  CHECK_FALSE(stack.effective(app::kMcpOptins).has_value());  // off for every project by default
}

TEST_CASE("Opt-in in a downloaded project is ignored",
          "[cap:agent-mcp-server][req:Disabled by default, per-project opt-in]") {
  app::SettingsStack stack;
  app::install_builtin_defaults(stack);
  // A downloaded project grants itself everything, and even carries an
  // opt-in record of its own: neither is read.
  stack.set(L::project, app::kMcpAllowedClasses, "read,edit,run");
  stack.set(L::project, app::kMcpOptins, safety::with_optin("", kProject.generic_string(), enabled({ToolClass::run})));
  stack.set(L::session, app::kMcpOptins, safety::with_optin("", kProject.generic_string(), enabled({ToolClass::run})));
  const auto loaded = safety::load_optin(stack, kProject);
  CHECK_FALSE(loaded.optin.enabled);
  const auto start = safety::check_start(loaded.optin, stack, false, kProject);
  REQUIRE_FALSE(start.ok());
  CHECK(start.error().code == codes::kNotEnabled);
  CHECK(start.error().text.find("hefesto-cli mcp enable --project /work/p") != std::string::npos);
  CHECK(safety::compute_grant(loaded.optin, stack, std::nullopt).classes.empty());
}

TEST_CASE("Project narrows the grant", "[cap:agent-mcp-server][req:Disabled by default, per-project opt-in]") {
  auto stack = user_optin(enabled({ToolClass::read, ToolClass::edit, ToolClass::run}));
  stack.set(L::project, app::kMcpAllowedClasses, "read");
  const auto loaded = safety::load_optin(stack, kProject);
  REQUIRE(loaded.optin.enabled);
  CHECK(safety::compute_grant(loaded.optin, stack, std::nullopt).classes == std::set<ToolClass>{ToolClass::read});
  // A project can never widen the user's grant.
  auto narrow = user_optin(enabled({ToolClass::read}));
  narrow.set(L::project, app::kMcpAllowedClasses, "read,edit,run");
  CHECK(safety::compute_grant(safety::load_optin(narrow, kProject).optin, narrow, std::nullopt).classes ==
        std::set<ToolClass>{ToolClass::read});
  // A session layer that sets the classes narrows further; it cannot undo the project's narrowing.
  stack.set(L::session, app::kMcpAllowedClasses, "read,edit");
  CHECK(safety::compute_grant(loaded.optin, stack, std::nullopt).classes == std::set<ToolClass>{ToolClass::read});
  // A malformed value grants nothing, and the server refuses to start.
  stack.set(L::project, app::kMcpAllowedClasses, "everything");
  CHECK(safety::compute_grant(loaded.optin, stack, std::nullopt).classes.empty());
  CHECK(safety::check_start(loaded.optin, stack, false, kProject).error().code == codes::kProjectRestricted);
}

TEST_CASE("Edit not granted: the grant keeps edit out", "[cap:agent-mcp-server][req:Tool classes and allowlist]") {
  safety::OptIn defaults;
  CHECK(defaults.classes == std::set<ToolClass>{ToolClass::read});  // enabling grants read only
  auto stack = user_optin(enabled({ToolClass::read, ToolClass::edit}));
  const auto optin = safety::load_optin(stack, kProject).optin;
  // --allow only narrows.
  const auto grant = safety::compute_grant(optin, stack, std::set<ToolClass>{ToolClass::read, ToolClass::run});
  CHECK(grant.classes == std::set<ToolClass>{ToolClass::read});
  CHECK_FALSE(grant.classes.contains(ToolClass::edit));
  safety::OptIn denying = optin;
  denying.denied_tools = {"paint"};
  CHECK(safety::compute_grant(denying, stack, std::nullopt).denied_tools.contains("paint"));
  CHECK_FALSE(safety::compute_grant(denying, stack, std::nullopt).allows(ToolClass::edit, "paint"));
}

TEST_CASE("Confidential without acknowledgment",
          "[cap:agent-mcp-server][req:Confidential projects]"
          "[cap:agent-model-providers][req:Disabled by default, per-project opt-in]") {
  auto stack = user_optin(enabled({ToolClass::read}));
  stack.set(L::project, app::kConfidential, "true");
  CHECK(safety::is_confidential(stack));
  const auto optin = safety::load_optin(stack, kProject).optin;
  const auto start = safety::check_start(optin, stack, safety::is_confidential(stack), kProject);
  REQUIRE_FALSE(start.ok());
  CHECK(start.error().code == codes::kConfidential);
  CHECK(start.error().text.find("--acknowledge-confidential") != std::string::npos);
  safety::OptIn acknowledged = optin;
  acknowledged.confidential_ack = true;
  CHECK(safety::check_start(acknowledged, stack, true, kProject).ok());
  // A session layer cannot switch the project's confidential state off.
  stack.set(L::session, app::kConfidential, "false");
  CHECK(safety::is_confidential(stack));
  // The PDK manager's per-user mark makes a project confidential too.
  app::SettingsStack plain;
  CHECK_FALSE(safety::is_confidential(plain));
  CHECK(safety::is_confidential(plain, true));
}

TEST_CASE("project setting mcp-disabled refuses the start",
          "[cap:agent-mcp-server][req:Disabled by default, per-project opt-in]") {
  auto stack = user_optin(enabled({ToolClass::read}));
  stack.set(L::project, app::kMcpDisabled, "on");
  const auto start = safety::check_start(safety::load_optin(stack, kProject).optin, stack, false, kProject);
  REQUIRE_FALSE(start.ok());
  CHECK(start.error().code == codes::kProjectRestricted);
}

TEST_CASE("a malformed or oversized opt-in record is disabled with a warning",
          "[cap:agent-mcp-server][req:MCP input limits]") {
  app::SettingsStack stack;
  stack.set(L::user, app::kMcpOptins, "{not json");
  auto loaded = safety::load_optin(stack, kProject);
  CHECK_FALSE(loaded.optin.enabled);
  REQUIRE(loaded.warning.has_value());
  CHECK(loaded.warning->severity == hefesto::diag::Severity::warning);

  stack.set(L::user, app::kMcpOptins, R"({"/work/p":{"enabled":true,"classes":["read","root"]}})");
  loaded = safety::load_optin(stack, kProject);
  CHECK_FALSE(loaded.optin.enabled);
  CHECK(loaded.warning.has_value());

  safety::OptIn huge = enabled({ToolClass::read});
  for (int i = 0; i < 7000; ++i) {
    huge.denied_tools.insert("tool_" + std::to_string(i));
  }
  stack.set(L::user, app::kMcpOptins, safety::with_optin("", kProject.generic_string(), huge));
  loaded = safety::load_optin(stack, kProject);
  CHECK_FALSE(loaded.optin.enabled);
  REQUIRE(loaded.warning.has_value());
  CHECK(loaded.warning->text.find("64 KiB") != std::string::npos);
}

TEST_CASE("save_optin keeps the other user settings and records",
          "[cap:agent-mcp-server][req:Disabled by default, per-project opt-in]") {
  hefesto::mcp::test::TestDir dir;
  const auto prefs = dir.path() / "prefs" / "preferences.json";
  hefesto::mcp::test::write_file(prefs, R"({"units": "microns"})");
  hefesto::platform::LocalFileSystem fs;
  REQUIRE(safety::save_optin(fs, prefs, "/work/a", enabled({ToolClass::read, ToolClass::edit})).ok());
  REQUIRE(safety::save_optin(fs, prefs, "/work/b", enabled({ToolClass::read})).ok());
  app::SettingsStack stack;
  REQUIRE(app::load_preferences(fs, prefs, stack).ok());
  CHECK(stack.value_in(L::user, "units") == "microns");
  CHECK(safety::load_optin(stack, "/work/a").optin.classes == std::set<ToolClass>{ToolClass::read, ToolClass::edit});
  CHECK(safety::load_optin(stack, "/work/b").optin.enabled);
  REQUIRE(safety::save_optin(fs, prefs, "/work/a", std::nullopt).ok());
  REQUIRE(app::load_preferences(fs, prefs, stack).ok());
  CHECK_FALSE(safety::load_optin(stack, "/work/a").optin.enabled);
  CHECK(safety::load_optin(stack, "/work/b").optin.enabled);
}

TEST_CASE("the opt-in key is the canonical project path",
          "[cap:agent-mcp-server][req:Disabled by default, per-project opt-in]") {
  hefesto::mcp::test::TestDir dir;
  std::filesystem::create_directories(dir.path() / "real");
  std::filesystem::create_directory_symlink(dir.path() / "real", dir.path() / "link");
  CHECK(safety::optin_key(dir.path() / "link") == (dir.path() / "real").generic_string());
  CHECK(safety::optin_key(dir.path() / "real" / ".." / "real") == (dir.path() / "real").generic_string());
}
