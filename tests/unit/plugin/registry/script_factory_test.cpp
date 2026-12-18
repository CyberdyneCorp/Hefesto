// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The default factory's route for script plugins (design "As landed (R2):
// THREAD and FAULT"): Services::script_factory, or PLUGIN-LOAD-018 when the
// host has none (capability plugin-api, Requirement "Plugin lifecycle").
// Owner: LOADER/RUNTIME.

#include <catch2/catch_test_macros.hpp>

#include "registry/runtime_fixture.hpp"

namespace {

using namespace hefesto::plugin;
using test::RuntimeFixture;

nlohmann::ordered_json script_manifest() {
  auto m = RuntimeFixture::plugin("org.example.tclplug", "1.0.0", "tclplug");
  m["kind"] = "script";
  m["entry"] = "main.tcl";
  m.erase("platforms");
  return m;
}

std::unique_ptr<Runtime> make(RuntimeFixture& f, InstanceFactory script_factory) {
  Services services;
  services.files = &f.files;
  services.loader = &f.no_loader;
  services.commands = &f.commands;
  services.sink = &f.sink;
  services.platform = "linux-x86_64";
  services.roots = {{registry::RootKind::user, test::kUserRoot}};
  services.host_version = *manifest::SemVer::parse("1.5.0");
  services.script_factory = std::move(script_factory);
  return std::make_unique<Runtime>(std::move(services), RuntimeFixture::default_options());
}

}  // namespace

TEST_CASE("A script plugin on a host without script support fails with PLUGIN-LOAD-018",
          "[cap:plugin-api][req:Plugin lifecycle]") {
  RuntimeFixture f;
  f.install(test::kUserRoot, script_manifest());
  auto runtime = make(f, {});
  runtime->start();
  CHECK(runtime->state("org.example.tclplug") == State::failed);
  const auto* d = f.find_code("PLUGIN-LOAD-018");
  REQUIRE(d != nullptr);
  CHECK(d->text ==
        "org.example.tclplug 1.0.0 is a script plugin; script plugins are not available on this host");
}

TEST_CASE("A script plugin goes to the host's script factory", "[cap:plugin-api][req:Plugin lifecycle]") {
  RuntimeFixture f;
  f.install(test::kUserRoot, script_manifest());
  test::FakeBehaviour behaviour;
  Runtime* seen = nullptr;
  auto runtime = make(f, [&](const LoadRequest& request) -> hefesto::diag::Outcome<std::unique_ptr<Instance>> {
    seen = request.runtime;
    return std::unique_ptr<Instance>(
        std::make_unique<test::FakeInstance>(request.plugin.manifest.prefix, request.commands, behaviour));
  });
  runtime->start();
  CHECK(runtime->state("org.example.tclplug") == State::active);
  CHECK(behaviour.inits == 1);
  CHECK(seen == runtime.get());
  CHECK_FALSE(f.has_code("PLUGIN-LOAD-018"));
}
