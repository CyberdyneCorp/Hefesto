// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `plugin` command (m13-plugins task 6.7, Q-PLUGIN-22): list in text and
// JSON, info, enable and disable through the dispatcher, `verify` answering
// CORE-NOTIMPL until R3, and "PDK script cannot enable a plugin"
// (PLUGIN-CLI-03). Owner: LOADER.

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/plugin/registry/codes.hpp"
#include "hefesto/plugin/registry/plugin_command.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "registry/runtime_fixture.hpp"

using namespace hefesto;
using namespace hefesto::plugin;
using namespace hefesto::plugin::test;

namespace {

constexpr const char* kTags = "[cap:plugin-packaging-and-distribution][req:Plugin command]";

struct CommandFixture {
  CommandFixture() {
    REQUIRE(register_plugin_command(f.commands));
    f.install(kUserRoot, RuntimeFixture::plugin("org.example.viafix", "1.2.0", "viafix"));
    f.install(kUserRoot, RuntimeFixture::plugin("org.example.geomkit", "2.3.1", "geomkit"));
    runtime = f.make();
    runtime->start();
  }

  hefesto::cmd::CommandResult run(std::vector<std::string> args, hefesto::cmd::Origin origin = hefesto::cmd::Origin::cli) {
    return dispatcher.execute(hefesto::cmd::Invocation{"plugin", std::move(args), origin, std::nullopt});
  }

  RuntimeFixture f;
  std::unique_ptr<Runtime> runtime;
  platform::PortableServices services{platform::PortableOptions{{}, {}, true, true}};
  settings::ProjectSettings project;
  hefesto::cmd::ScriptSession script{project};
  hefesto::cmd::Dispatcher dispatcher{f.commands, services.view(), project, script};
};

std::string first_code(const hefesto::cmd::CommandResult& r) {
  return r.diagnostics.empty() ? std::string{} : r.diagnostics.front().code;
}

}  // namespace

TEST_CASE("plugin list prints id, version, kind, state and trust", kTags) {
  CommandFixture c;
  const auto r = c.run({"list"});
  REQUIRE(r.ok());
  CHECK(r.value.to_string() ==
        "org.example.geomkit\t2.3.1\tnative\tactive\tunsigned\n"
        "org.example.viafix\t1.2.0\tnative\tactive\tunsigned");
}

TEST_CASE("plugin list -json prints the same fields as JSON", kTags) {
  CommandFixture c;
  const auto r = c.run({"list", "-json"});
  REQUIRE(r.ok());
  const auto j = nlohmann::json::parse(r.value.to_string());
  REQUIRE(j.size() == 2);
  CHECK(j[0]["id"] == "org.example.geomkit");
  CHECK(j[0]["version"] == "2.3.1");
  CHECK(j[0]["kind"] == "native");
  CHECK(j[0]["state"] == "active");
  CHECK(j[0]["trust"] == "unsigned");
  CHECK(c.run({"list", "-xml"}).diagnostics.front().code == "CMD-USAGE-001");
}

TEST_CASE("plugin info, disable and enable act on the session's plugin set", kTags) {
  CommandFixture c;
  const auto info = c.run({"info", "org.example.viafix"});
  REQUIRE(info.ok());
  CHECK(info.value.to_string().find("prefix viafix\n") != std::string::npos);
  CHECK(info.value.to_string().find("state active\n") != std::string::npos);
  REQUIRE(c.run({"disable", "org.example.viafix"}).ok());
  CHECK(c.runtime->state("org.example.viafix") == State::disabled);
  CHECK(c.f.commands.find("viafix::greet") == nullptr);
  REQUIRE(c.run({"enable", "org.example.viafix"}).ok());
  CHECK(c.runtime->state("org.example.viafix") == State::active);
  CHECK(first_code(c.run({"enable", "org.example.nothing"})) == registry::codes::kLoadUnknownPlugin);
}

TEST_CASE("plugin verify answers not implemented until packages land", kTags) {
  CommandFixture c;
  const auto r = c.run({"verify", "org.example.viafix"});
  REQUIRE_FALSE(r.ok());
  CHECK(first_code(r).starts_with("CORE-NOTIMPL-"));
}

TEST_CASE("PDK script cannot enable a plugin", kTags) {
  CommandFixture c;
  REQUIRE(c.run({"disable", "org.example.viafix"}).ok());
  // A PDK startup script line runs with origin `script` (the sandbox).
  hefesto::cmd::Invocation line{"plugin", {"enable", "org.example.viafix"}, hefesto::cmd::Origin::script,
                       hefesto::diag::SourceLocation{"/pdk/sky130A/libs.tech/magic/sky130A.magicrc", 12}};
  const auto r = c.dispatcher.execute(line);
  REQUIRE_FALSE(r.ok());
  CHECK(first_code(r).starts_with("SCRIPT-SANDBOX-"));
  const auto* where = std::get_if<hefesto::diag::SourceLocation>(&r.diagnostics.front().location);
  REQUIRE(where != nullptr);  // names the script and line
  CHECK(where->line == 12);
  CHECK(c.runtime->state("org.example.viafix") == State::disabled);
  // Plugins may not run it either.
  CHECK(first_code(c.run({"list"}, hefesto::cmd::Origin::plugin)).starts_with("SCRIPT-SANDBOX-"));
}

TEST_CASE("Plugin command in batch", "[cap:plugin-api][req:Plugins in headless runs]") {
  // A headless session with --plugin org.example.viafix: the plugin's command
  // runs through the session dispatcher like a built-in one, other plugins
  // stay unloaded. (The hefesto-cli run with the viafix fixture and
  // `save top` is PLUGIN-CLI-01, replayed once the command bridge registers
  // real plugin commands.)
  RuntimeFixture f;
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.viafix", "1.2.0", "viafix"));
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.other", "1.0.0", "other"));
  Options options = RuntimeFixture::default_options();
  options.only = {{"org.example.viafix", manifest::Range{}, "*"}};
  auto runtime = f.make(options);
  runtime->start();
  platform::PortableServices services{platform::PortableOptions{{}, {}, true, true}};
  settings::ProjectSettings project;
  hefesto::cmd::ScriptSession script{project};
  hefesto::cmd::Dispatcher dispatcher{f.commands, services.view(), project, script};
  const auto r =
      dispatcher.execute(hefesto::cmd::Invocation{"viafix::greet", {}, hefesto::cmd::Origin::cli, std::nullopt});
  REQUIRE(r.ok());
  CHECK(r.value.to_string() == "hi");
  CHECK_FALSE(
      dispatcher.execute(hefesto::cmd::Invocation{"other::greet", {}, hefesto::cmd::Origin::cli, std::nullopt}).ok());
}
