// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// plugin_builtin_test_host (m13-plugins task 6.8, Q-PLUGIN-26): hello-c and
// hello-cpp compiled in with -DHF_BUILTIN_PREFIX and listed in the
// generated static table. "Two built-ins in one binary" (PLUGIN-PLAT-04).
// Owner: LOADER.

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/plugin/loader/builtin_table.hpp"
#include "hefesto/plugin/registry/runtime.hpp"
#include "hefesto/settings/project_settings.hpp"

using namespace hefesto;

TEST_CASE("Two built-ins in one binary", "[cap:plugin-security-and-platforms][req:Built-in plugin table]") {
  const auto table = plugin::loader::builtin_plugins();
  REQUIRE(table.size() == 2);
  CHECK(table[0].prefix == "hello");
  CHECK(table[1].prefix == "hellocpp");
  CHECK(table[0].entry != nullptr);
  CHECK(table[1].entry != nullptr);
  CHECK(reinterpret_cast<void*>(table[0].entry) != reinterpret_cast<void*>(table[1].entry));  // NOLINT

  platform::MemoryFileSystem files;
  cmd::CommandRegistry registry;
  diag::CollectingSink sink;
  plugin::Services services;
  services.files = &files;
  services.commands = &registry;
  services.sink = &sink;
  services.platform = std::string{plugin::build_platform()};
  services.builtins = table;
  services.host_version = *plugin::manifest::SemVer::parse("1.0.0");
  plugin::Options options;  // no developer mode: built-ins have trust hefesto
  options.yes_permissions = std::vector<std::string>{};
  plugin::Runtime runtime(std::move(services), std::move(options));
  runtime.start();
  for (const auto& d : sink.snapshot()) {
    UNSCOPED_INFO(d.code << ": " << d.text);
  }
  CHECK(runtime.state("org.hefesto.samples.hello-c") == plugin::State::active);
  CHECK(runtime.state("org.hefesto.samples.hello-cpp") == plugin::State::active);
  CHECK(runtime.info("org.hefesto.samples.hello-c")->trust == plugin::registry::Trust::hefesto);

  platform::PortableServices host{platform::PortableOptions{{}, {}, true, true}};
  settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::Dispatcher dispatcher{registry, host.view(), project, script};
  const auto c = dispatcher.execute(cmd::Invocation{"hello::greet", {"-name", "ada"}, cmd::Origin::cli, std::nullopt});
  const auto cpp =
      dispatcher.execute(cmd::Invocation{"hellocpp::greet", {"-name", "ada"}, cmd::Origin::cli, std::nullopt});
  CHECK(c.ok());
  CHECK(cpp.ok());
  CHECK(c.value.to_string() == "hi ada");
  CHECK(cpp.value.to_string() == "hi ada");
}
