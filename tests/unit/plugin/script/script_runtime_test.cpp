// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Script plugins under the session's plugin::Runtime, loaded through the
// factory seam (registry::Services::factory = script::make_factory): the
// Runtime discovers the manifest, grants the permissions, attaches the
// dispatcher, and the script loader takes the bridge, editor and settings
// from it (capability plugin-api, Requirements "Script plugins", "Plugin
// lifecycle"). Owner: SCRIPT.

#include "script/script_fixture.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <memory>
#include <string>

namespace hefesto::plugin::test {

TEST_CASE("A script plugin loads, disables and re-enables through the Runtime",
          "[cap:plugin-api][req:Script plugins][req:Plugin lifecycle]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  (void)fx.install({.script = R"tcl(
hefesto::plugin::register_command greet {{name string required}} { return "hi $name" }
)tcl"});
  registry::Services services;
  services.files = &fx.session.files();
  services.commands = &fx.session.commands();
  services.sink = &fx.sink;
  services.platform = "macos-arm64";
  services.roots = {{registry::RootKind::user, kScriptRoot}};
  services.host_version = *manifest::SemVer::parse("1.0.0");
  // Only the file system: the bridge, editor and settings come from the Runtime.
  services.factory = script::make_factory(fx.host_with_files_only("/appdata", true));
  registry::Options options;
  options.developer_mode = true;
  options.yes_permissions = std::vector<std::string>{"layout.read", "layout.write"};
  auto runtime = std::make_unique<registry::Runtime>(std::move(services), options);
  runtime->attach(fx.session.dispatcher(), "/work");
  runtime->start();
  for (const auto& d : fx.sink.snapshot()) {
    UNSCOPED_INFO(d.code << ": " << d.text);
  }
  REQUIRE(runtime->state("org.example.hello") == registry::State::active);
  CHECK(fx.session.run("hello::greet -name ada").value.to_string() == "hi ada");
  REQUIRE(runtime->disable("org.example.hello").ok());
  CHECK_FALSE(fx.session.run("hello::greet -name ada").ok());
  REQUIRE(runtime->enable("org.example.hello").ok());
  CHECK(fx.session.run("hello::greet -name ada").value.to_string() == "hi ada");
  runtime.reset();  // shuts the plugin down
  CHECK_FALSE(fx.session.run("hello::greet -name ada").ok());
}

TEST_CASE("A script plugin without a session is refused", "[cap:plugin-api][req:Script plugins]") {
  ScriptFixture fx{true};
  const registry::Discovered d = fx.install({.script = "set x 1"});
  const std::vector<std::string> granted;
  hefesto::cmd::CommandRegistry lonely;  // no Runtime owns it
  const auto made = script::make_instance(registry::LoadRequest{d, granted, &lonely, fx.sink},
                                          fx.host_with_files_only({}, false));
  REQUIRE_FALSE(made.ok());
  CHECK(made.error().code == script::codes::kCannotLoad);
}

TEST_CASE("An unreadable entry script fails init", "[cap:plugin-api][req:Script plugins]") {
  ScriptFixture fx{true};
  script::ScriptPlugin& plugin = fx.make({.script = "set x 1"});
  REQUIRE(fx.session.files().remove(fx.dir("org.example.hello") / "main.tcl").ok());
  const auto status = plugin.init();
  REQUIRE_FALSE(status.ok());
  CHECK(status.error().code == "PLUGIN-LOAD-005");
  CHECK(status.error().text.find("main.tcl") != std::string::npos);
}

}  // namespace hefesto::plugin::test
