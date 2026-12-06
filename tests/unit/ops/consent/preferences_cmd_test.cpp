// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `preferences` (capability hefesto-product-operations "Operations settings
// and consent"; openspec/changes/m13-operations tasks.md 4.1-4.3, 15.1-15.2):
// the commands the desktop's first-launch sheet and Privacy & Updates panes
// issue, on a temporary state folder. Nothing opens a connection.
//
// Owner: CONSENT.

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <unistd.h>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"

namespace cmd = hefesto::cmd;

#define CONSENT_TAGS "[cap:hefesto-product-operations][req:Operations settings and consent]"

namespace {

struct Fixture {
  std::filesystem::path root;
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, true, true}};
  hefesto::settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::CommandRegistry registry;
  std::optional<cmd::Dispatcher> dispatcher;

  Fixture() {
    root = std::filesystem::temp_directory_path() / ("hefesto-ops-preferences-" + std::to_string(::getpid()));
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root);
    ::setenv("HEFESTO_STATE_DIR", root.c_str(), 1);
    REQUIRE(cmd::register_all_commands(registry));
    dispatcher.emplace(registry, services.view(), project, script);
  }
  ~Fixture() {
    ::unsetenv("HEFESTO_STATE_DIR");
    std::filesystem::remove_all(root);
  }
  Fixture(const Fixture&) = delete;
  Fixture& operator=(const Fixture&) = delete;

  cmd::CommandResult run(std::vector<std::string> args) {
    cmd::Invocation invocation;
    invocation.name = "preferences";
    invocation.args = std::move(args);
    return dispatcher->execute(invocation);
  }

  [[nodiscard]] std::string read(const std::filesystem::path& relative) const {
    std::ifstream in(root / relative, std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
  }
};

}  // namespace

TEST_CASE("preferences set writes a consent setting to the user preferences", CONSENT_TAGS) {
  Fixture f;
  REQUIRE(f.run({"set", "privacy.telemetry", "on"}).ok());
  REQUIRE(f.run({"set", "privacy.crash-reports", "never"}).ok());
  const std::string saved = f.read("preferences.json");
  CHECK(saved.find("privacy.telemetry") != std::string::npos);
  CHECK(saved.find("never") != std::string::npos);
  // Read back through `updates`, which resolves the same preferences file.
  REQUIRE(f.run({"set", "updates.check", "off"}).ok());
  cmd::Invocation status;
  status.name = "updates";
  status.args = {"status"};
  CHECK(f.dispatcher->execute(status).value.to_string().find("checks off (user)") != std::string::npos);
}

TEST_CASE("preferences set refuses other settings and values outside the allowed set", CONSENT_TAGS) {
  Fixture f;
  const auto endpoint = f.run({"set", "updates.feed-url", "https://example.invalid/feed"});
  REQUIRE_FALSE(endpoint.ok());
  CHECK(endpoint.diagnostics.front().code == "OPS-CONSENT-005");
  CHECK_FALSE(f.run({"set", "privacy.telemetry", "maybe"}).ok());
  CHECK_FALSE(f.run({"set", "magic-compat", "off"}).ok());
  CHECK_FALSE(f.run({}).ok());
  CHECK_FALSE(std::filesystem::exists(f.root / "preferences.json"));
}

TEST_CASE("preferences firstlaunch done records the answered sheet", CONSENT_TAGS) {
  Fixture f;
  CHECK_FALSE(std::filesystem::exists(f.root / "ops" / "first-launch.json"));
  REQUIRE(f.run({"firstlaunch", "done"}).ok());
  CHECK(f.read("ops/first-launch.json") == "{\"answered\":true,\"version\":1}\n");
  CHECK_FALSE(f.run({"firstlaunch", "later"}).ok());
}

TEST_CASE("preferences preview prints the bytes of each category", CONSENT_TAGS) {
  Fixture f;
  const auto crash = f.run({"preview", "crash-report"});
  REQUIRE(crash.ok());
  CHECK(crash.value.to_string().find("hefesto-crash/1") != std::string::npos);
  // No feed is configured in test builds: nothing would be sent.
  const auto update = f.run({"preview", "update-check"});
  REQUIRE(update.ok());
  CHECK(update.value.to_string().empty());
  CHECK(f.run({"preview", "telemetry"}).ok());
  CHECK_FALSE(f.run({"preview", "everything"}).ok());
}
