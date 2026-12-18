// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Script plugins with the round-2 THREAD services (integration of the
// RUNTIME and SCRIPT workstreams, m13-plugins round 2):
// - hefesto::plugin::post_command queues a line that runs between commands
//   (Q-PLUGIN-52), through the Runtime's script factory as hefesto-cli
//   wires it;
// - a script exporter stays on the command thread when the session has an
//   executor (Q-PLUGIN-51; regression: it ran on a worker, outside the
//   thread its interpreter belongs to);
// - istream_read's 16 MiB cap per call, at and one past it (Q-PLUGIN-58).
// Capability plugin-api, Requirements "Script plugins", "Threading rules",
// "Plugin input limits". Owner: INTEGRATION.

#include "script/script_fixture.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <memory>
#include <string>
#include <vector>

#include "hefesto/plugin/thread/threads.hpp"


namespace hefesto::plugin::test {

TEST_CASE("A script plugin posts a command that runs between commands",
          "[cap:plugin-api][req:Script plugins][req:Threading rules]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  (void)fx.install({.script = R"tcl(
hefesto::plugin::register_command poke {} {
    hefesto::plugin::post_command "paint m1"
    return queued
} -mutates 1
)tcl"});
  registry::Services services;
  services.files = &fx.session.files();
  services.commands = &fx.session.commands();
  services.sink = &fx.sink;
  services.platform = "macos-arm64";
  services.roots = {{registry::RootKind::user, kScriptRoot}};
  services.host_version = *manifest::SemVer::parse("1.0.0");
  // The route hefesto-cli uses (src/cli/plugin_mode.cpp): the default
  // factory sends kind `script` to Services::script_factory.
  services.script_factory = script::make_factory(fx.host_with_files_only("/appdata", true));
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
  fx.session.edit_new("top");
  fx.session.ok("box values 0 0 10 10");
  const std::string before = fx.session.paint("top");
  CHECK(fx.session.run("hello::poke").value.to_string() == "queued");
  runtime->drain();  // the post-command update drains too; a second drain is a no-op
  CHECK(fx.session.paint("top") != before);
  CHECK(runtime->threads().posts().size() == 0);
  fx.session.ok("undo");  // the posted line is its own undo step
  CHECK(fx.session.paint("top") == before);
  runtime.reset();
}

TEST_CASE("A script exporter runs on the command thread when the session has an executor",
          "[cap:plugin-api][req:Script plugins][req:Threading rules]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  fx.session.io().delegate_exporters = true;
  fx.session.edit_new("top");
  fx.session.ok("box values 0 0 10 10");
  fx.session.ok("paint m1");
  (void)fx.load({.script = R"tcl(
hefesto::plugin::register_exporter hello.probe {.probe} {
    # snapshot_open is command-thread: it fails on a worker.
    set s [hefesto::plugin::snapshot_open]
    hefesto::plugin::release $s
    hefesto::plugin::ostream_write $out "[llength [hefesto::plugin::snapshot_paint $snapshot $cell m1]]\n"
}
)tcl",
                 .provides = {"exporter"}});
  const auto result = fx.session.run("export -format hello.probe /work/top.probe");
  for (const auto& d : result.diagnostics) {
    UNSCOPED_INFO(d.code << ": " << d.text);
  }
  REQUIRE(result.ok());
  CHECK(fx.session.files().read("/work/top.probe").value() == "1\n");
}

TEST_CASE("Script istream_read: 16 MiB per call; one byte more refused",
          "[cap:plugin-api][req:Plugin input limits][req:Script plugins]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  fx.session.edit_new("top");
  script::ScriptPlugin& plugin = fx.load({.script = R"tcl(
hefesto::plugin::register_importer hello.cap {.cap} {
    set ::at [catch {hefesto::plugin::istream_read $in 16777216} ::at_text]
    set ::past [catch {hefesto::plugin::istream_read $in 16777217} ::past_text]
}
)tcl",
                                          .provides = {"importer"}});
  REQUIRE(fx.session.files().write_atomic("/work/in.cap", "abc").ok());
  fx.session.ok("import -format hello.cap /work/in.cap");
  auto value = [&](std::string_view name) { return plugin.interpreter()->get_var(name)->to_string(); };
  CHECK(value("::at") == "0");
  CHECK(value("::at_text") == "abc");
  CHECK(value("::past") == "1");
  CHECK(value("::past_text") == "istream_read: the count must be 0-16777216 bytes");  // PLUGIN-SCR-005
}

// Regression (review of PR #198): a script plugin's enable did not reset its
// fault counter, so after a re-enable it went from 5 to 6..10 and was never
// disabled again (the counter fires only when it reaches 5); its init and
// shutdown were not counted callbacks (Q-PLUGIN-54).
TEST_CASE("A script plugin re-enabled after its fault limit is disabled again by five more faults",
          "[cap:plugin-api][req:Fault counter and breadcrumbs][req:Script plugins]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  int disables = 0;
  fx.services.on_fault_limit = [&disables](abi::PluginSlot&) { ++disables; };
  script::ScriptPlugin& plugin = fx.load({.script = "hefesto::plugin::register_command boom {} { error kaboom }"});
  const auto fault_five_times = [&] {
    for (int i = 0; i < 5; ++i) {
      CHECK_FALSE(fx.session.run("hello::boom").ok());
    }
  };
  fault_five_times();
  CHECK(disables == 1);
  plugin.shutdown();  // the runtime disables it between commands; `plugin enable` runs init again
  REQUIRE(plugin.init().ok());
  CHECK(plugin.slot().faults.value() == 0);
  fault_five_times();
  CHECK(disables == 2);
}

TEST_CASE("A script plugin's init and shutdown are counted callbacks",
          "[cap:plugin-api][req:Fault counter and breadcrumbs][req:Script plugins]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  script::ScriptPlugin& plugin = fx.make({.script = "error {init fails}"});
  CHECK_FALSE(plugin.init().ok());
  CHECK(plugin.slot().faults.value() == 1);
  script::ScriptPlugin& other = fx.load({.id = "org.example.other",
                                         .prefix = "other",
                                         .script = "hefesto::plugin::on_shutdown { error {shutdown fails} }"});
  CHECK(other.slot().faults.value() == 0);  // init succeeded
  other.shutdown();
  CHECK(other.slot().faults.value() == 1);
}

// Regression (review of PR #198): disabling a script plugin did not drop its
// posted lines (PLUGIN-THR-004); they ran later, even after a re-enable.
TEST_CASE("A script plugin's posted lines are dropped when it is disabled",
          "[cap:plugin-api][req:Threading rules][req:Script plugins]") {
  const bool compat = GENERATE(true, false);
  thread::Threads threads{nullptr};
  ScriptFixture fx{compat};
  fx.services.threads = &threads;
  fx.session.edit_new("top");
  fx.session.ok("box values 0 0 10 10");
  const std::string before = fx.session.paint("top");
  script::ScriptPlugin& plugin = fx.load({.script = R"tcl(
hefesto::plugin::register_command poke {} {
    hefesto::plugin::post_command "paint m1"
    return queued
} -mutates 1
)tcl"});
  CHECK(fx.session.run("hello::poke").ok());
  CHECK(threads.posts().pending(plugin.slot()) == 1);
  plugin.shutdown();
  CHECK(threads.posts().size() == 0);
  CHECK(fx.saw("PLUGIN-THR-004", "1 posted commands of org.example.hello were dropped"));
  REQUIRE(plugin.init().ok());
  threads.drain();
  CHECK(fx.session.paint("top") == before);
}

}  // namespace hefesto::plugin::test
