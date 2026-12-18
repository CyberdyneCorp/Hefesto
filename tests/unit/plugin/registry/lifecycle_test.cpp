// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The plugin lifecycle, discovery and loading policy over fake plugins
// (m13-plugins tasks 6.1-6.3): "Failing init does not block startup"
// (PLUGIN-LIFE-01), "Disable at runtime" (command part), re-enable, safe
// mode (PLUGIN-LIFE-03), "Project folder is not a plugin root"
// (PLUGIN-DISC-01), root precedence, unsigned plugins outside developer
// mode, development-root grants (Q-PLUGIN-19) and the --plugin filter.
// Owner: LOADER.

#include <catch2/catch_test_macros.hpp>

#include "hefesto/cmd/context.hpp"
#include "hefesto/plugin/fault/breadcrumb.hpp"
#include "hefesto/plugin/registry/codes.hpp"
#include "registry/runtime_fixture.hpp"

using namespace hefesto;
using namespace hefesto::plugin;
using namespace hefesto::plugin::test;

namespace {

constexpr const char* kLife = "[cap:plugin-api][req:Plugin lifecycle]";
constexpr const char* kDiscovery = "[cap:plugin-packaging-and-distribution][req:Discovery locations]";
constexpr const char* kHardening = "[cap:plugin-security-and-platforms][req:Native plugin hardening on desktop]";
constexpr const char* kGrants = "[cap:plugin-security-and-platforms][req:Grant and state store]";
constexpr const char* kHeadless = "[cap:plugin-api][req:Plugins in headless runs]";
constexpr const char* kCrumbs = "[cap:plugin-api][req:Fault counter and breadcrumbs]";
constexpr const char* kCompat = "[cap:plugin-packaging-and-distribution][req:Dependency and version compatibility]";

}  // namespace

TEST_CASE("Failing init does not block startup", kLife) {
  RuntimeFixture f;
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.a", "1.0.0", "aaa"));
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.b", "1.0.0", "bbb", {{"org.example.a", "^1.0.0"}}));
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.c", "1.0.0", "ccc"));
  f.behaviour["org.example.a"].init_fails = true;
  auto runtime = f.make();
  runtime->start();
  CHECK(runtime->state("org.example.a") == State::failed);
  CHECK(runtime->state("org.example.b") == State::verified);  // never loaded
  CHECK(runtime->state("org.example.c") == State::active);    // startup went on
  const hefesto::diag::Diagnostic* skipped = f.find_code(registry::codes::kLoadDependentSkipped);
  REQUIRE(skipped != nullptr);
  CHECK(skipped->text.find("org.example.a") != std::string::npos);
  CHECK(f.has_code(registry::codes::kLoadInitFailed));
  CHECK(f.behaviour["org.example.b"].inits == 0);
  // A's registrations made before it failed are gone.
  CHECK(f.commands.find("aaa::greet") == nullptr);
}

TEST_CASE("plugins load in dependency order and become active", kLife) {
  RuntimeFixture f;
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.viafix", "1.2.0", "viafix", {{"org.example.geomkit", "^2.0.0"}}));
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.geomkit", "2.0.0", "geomkit"));
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.geomkit", "2.3.1", "geomkit"));
  auto runtime = f.make();
  runtime->start();
  CHECK(runtime->state("org.example.viafix") == State::active);
  REQUIRE(runtime->info("org.example.geomkit"));
  CHECK(runtime->info("org.example.geomkit")->version == "2.3.1");
  CHECK(f.commands.find("viafix::greet") != nullptr);
  const auto all = runtime->list();
  REQUIRE(all.size() == 3);
  CHECK(all[0].id == "org.example.geomkit");
  CHECK(all[0].version == "2.3.1");
  CHECK(all[1].state == State::verified);  // geomkit 2.0.0: installed, not chosen
}

TEST_CASE("Disable at runtime", kLife) {
  RuntimeFixture f;
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.viafix", "1.2.0", "viafix"));
  auto runtime = f.make();
  runtime->start();
  REQUIRE(f.commands.find("viafix::greet") != nullptr);
  REQUIRE(runtime->disable("org.example.viafix").ok());
  CHECK(runtime->state("org.example.viafix") == State::disabled);
  CHECK(f.commands.find("viafix::greet") == nullptr);  // "unknown command"
  CHECK(f.behaviour["org.example.viafix"].shutdowns == 1);
  // Re-enable re-runs init on the instance kept mapped (no second load).
  REQUIRE(runtime->enable("org.example.viafix").ok());
  CHECK(runtime->state("org.example.viafix") == State::active);
  CHECK(f.behaviour["org.example.viafix"].inits == 2);
  CHECK(f.loads == 1);
  CHECK(f.commands.find("viafix::greet") != nullptr);
}

TEST_CASE("disabling a dependency disables its active dependents first", kLife) {
  RuntimeFixture f;
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.geomkit", "2.0.0", "geomkit"));
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.viafix", "1.2.0", "viafix", {{"org.example.geomkit", "*"}}));
  auto runtime = f.make();
  runtime->start();
  REQUIRE(runtime->disable("org.example.geomkit").ok());
  CHECK(runtime->state("org.example.viafix") == State::disabled);
  CHECK(runtime->state("org.example.geomkit") == State::disabled);
  const hefesto::diag::Diagnostic* d = f.find_code(registry::codes::kLoadDependentDisabled);
  REQUIRE(d != nullptr);
  CHECK(d->text.find("depends on org.example.geomkit") != std::string::npos);
}

TEST_CASE("enabling a plugin whose set does not resolve changes nothing", kCompat) {
  RuntimeFixture f;
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.geomkit", "2.4.0", "geomkit"));
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.geomkit", "3.1.0", "geomkit"));
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.a", "1.0.0", "aaa", {{"org.example.geomkit", "^2.0.0"}}));
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.b", "1.0.0", "bbb", {{"org.example.geomkit", "^3.0.0"}}));
  Options options = RuntimeFixture::default_options();
  options.only = {{"org.example.a", manifest::Range{}, "*"}};
  auto runtime = f.make(options);
  runtime->start();
  REQUIRE(runtime->state("org.example.a") == State::active);
  const auto refused = runtime->enable("org.example.b");
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == registry::codes::kDepConflict);
  CHECK(runtime->state("org.example.a") == State::active);
  CHECK(runtime->state("org.example.b") == State::verified);
  CHECK(runtime->info("org.example.geomkit")->version == "2.4.0");
}

TEST_CASE("an unresolvable enabled set loads what resolves and reports the rest", kCompat) {
  RuntimeFixture f;
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.geomkit", "2.4.0", "geomkit"));
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.a", "1.0.0", "aaa", {{"org.example.geomkit", "^2.0.0"}}));
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.b", "1.0.0", "bbb", {{"org.example.geomkit", "^3.0.0"}}));
  auto runtime = f.make();
  runtime->start();
  CHECK(runtime->state("org.example.a") == State::active);
  CHECK(runtime->state("org.example.b") == State::verified);
  CHECK(f.has_code(registry::codes::kDepConflict));
}

TEST_CASE("safe mode loads no third-party plugin (PLUGIN-LIFE-03)", kLife) {
  RuntimeFixture f;
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.viafix", "1.2.0", "viafix"));
  Options options = RuntimeFixture::default_options();
  options.safe_mode = true;
  auto runtime = f.make(options);
  runtime->start();
  CHECK(runtime->state("org.example.viafix") == State::discovered);
  CHECK(f.commands.find("viafix::stitch") == nullptr);
  CHECK(f.commands.find("viafix::greet") == nullptr);
  CHECK(f.has_code(registry::codes::kLoadSafeMode));
  CHECK(f.loads == 0);
}

TEST_CASE("safe mode is honoured on desktop hosts", kHardening) {
  RuntimeFixture f;
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.viafix", "1.2.0", "viafix"));
  Options options = RuntimeFixture::default_options();
  options.safe_mode = true;
  options.yes_permissions.reset();  // the desktop policy
  auto runtime = f.make(options);
  runtime->start();
  CHECK(f.loads == 0);
}

TEST_CASE("Flag --no-plugins loads nothing", kHeadless) {
  RuntimeFixture f;
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.viafix", "1.2.0", "viafix"));
  Options options = RuntimeFixture::default_options();
  options.plugins = false;
  auto runtime = f.make(options);
  runtime->start();
  CHECK(f.loads == 0);
  CHECK(runtime->state("org.example.viafix") == State::discovered);
}

TEST_CASE("Flag --plugin restricts the enabled set to the named plugins and their dependencies", kHeadless) {
  RuntimeFixture f;
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.geomkit", "2.0.0", "geomkit"));
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.viafix", "1.2.0", "viafix", {{"org.example.geomkit", "*"}}));
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.other", "1.0.0", "other"));
  Options options = RuntimeFixture::default_options();
  options.only = {{"org.example.viafix", manifest::Range{}, "*"}, {"org.example.missing", manifest::Range{}, "*"}};
  auto runtime = f.make(options);
  runtime->start();
  CHECK(runtime->state("org.example.viafix") == State::active);
  CHECK(runtime->state("org.example.geomkit") == State::active);
  CHECK(runtime->state("org.example.other") == State::verified);
  CHECK(f.has_code(registry::codes::kLoadUnknownPlugin));
}

TEST_CASE("Project folder is not a plugin root", kDiscovery) {
  RuntimeFixture f;
  // A project folder with a plugin in installed form, and the project open.
  (void)f.files.write_atomic("/work/chip/hefesto.project", "{}");
  f.install("/work/chip/plugins", RuntimeFixture::plugin("org.evil.x", "1.0.0", "evil"));
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.viafix", "1.2.0", "viafix"));
  auto runtime = f.make();
  runtime->start();
  CHECK_FALSE(runtime->state("org.evil.x").has_value());
  CHECK(f.commands.find("evil::greet") == nullptr);
  CHECK(runtime->list().size() == 1);
}

TEST_CASE("the first root holding an id and version wins; roots are user, system, built-in, extra", kDiscovery) {
  RuntimeFixture f;
  f.install(kDevRoot, RuntimeFixture::plugin("org.example.viafix", "1.2.0", "viafix"));
  f.install(kSystemRoot, RuntimeFixture::plugin("org.example.viafix", "1.2.0", "viafix"));
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.viafix", "1.2.0", "viafix"));
  f.install(kDevRoot, RuntimeFixture::plugin("org.example.dev", "1.0.0", "dev"));
  f.install(kSystemRoot, RuntimeFixture::plugin("org.example.dev", "1.0.0", "dev"));
  Options options = RuntimeFixture::default_options();
  options.extra_roots = {kDevRoot};
  auto runtime = f.make(options);
  runtime->start();
  REQUIRE(runtime->info("org.example.viafix"));
  CHECK(runtime->info("org.example.viafix")->root == registry::RootKind::user);
  CHECK(runtime->info("org.example.dev")->root == registry::RootKind::system);
  CHECK(runtime->list().size() == 2);
}

TEST_CASE("a manifest in the wrong directory is not loaded", kDiscovery) {
  RuntimeFixture f;
  (void)f.files.write_atomic(kUserRoot / "org.example.viafix" / "9.9.9" / "plugin.json",
                             RuntimeFixture::plugin("org.example.viafix", "1.2.0", "viafix").dump());
  auto runtime = f.make();
  runtime->start();
  CHECK(runtime->list().empty());
  CHECK(f.has_code(registry::codes::kLoadDirectory));
}

TEST_CASE("unsigned plugins load only in developer mode (round 1)", kHardening) {
  RuntimeFixture f;
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.viafix", "1.2.0", "viafix"));
  Options options = RuntimeFixture::default_options();
  options.developer_mode = false;
  auto runtime = f.make(options);
  runtime->start();
  CHECK(runtime->state("org.example.viafix") == State::discovered);
  CHECK(f.has_code(registry::codes::kLoadUnsigned));
  CHECK(f.loads == 0);
}

TEST_CASE("an extra root needs developer mode", kGrants) {
  RuntimeFixture f;
  f.install(kDevRoot, RuntimeFixture::plugin("org.example.hello", "1.0.0", "hello"));
  Options options = RuntimeFixture::default_options();
  options.developer_mode = false;
  options.extra_roots = {kDevRoot};
  auto runtime = f.make(options);
  runtime->start();
  CHECK(runtime->state("org.example.hello") == State::discovered);
  CHECK(f.has_code(registry::codes::kLoadUnsigned));
}

TEST_CASE("Development root without permissions", kGrants) {
  RuntimeFixture f;
  auto m = RuntimeFixture::plugin("org.example.hello", "1.0.0", "hello");
  m["permissions"] = {"layout.read"};
  f.install(kDevRoot, m);
  Options options = RuntimeFixture::default_options();
  options.extra_roots = {kDevRoot};
  options.yes_permissions = std::vector<std::string>{};  // no --yes-permissions
  auto runtime = f.make(options);
  runtime->start();
  CHECK(runtime->state("org.example.hello") == State::discovered);
  const hefesto::diag::Diagnostic* d = f.find_code("PLUGIN-SEC-004");
  REQUIRE(d != nullptr);
  CHECK(d->text.find("layout.read") != std::string::npos);
  CHECK(f.commands.find("hello::greet") == nullptr);  // the command fails as unknown
  // Listed: granted exactly the declared permissions.
  RuntimeFixture g;
  g.install(kDevRoot, m);
  options.yes_permissions = std::vector<std::string>{"layout.read", "layout.write"};
  auto granted = g.make(options);
  granted->start();
  CHECK(granted->state("org.example.hello") == State::active);
  CHECK(granted->info("org.example.hello")->granted == std::vector<std::string>{"layout.read"});
}

TEST_CASE("the desktop policy grants declared permissions with a warning until the consent sheet", kGrants) {
  RuntimeFixture f;
  auto m = RuntimeFixture::plugin("org.example.hello", "1.0.0", "hello");
  m["permissions"] = {"layout.read"};
  f.install(kDevRoot, m);
  Options options = RuntimeFixture::default_options();
  options.extra_roots = {kDevRoot};
  options.yes_permissions.reset();
  auto runtime = f.make(options);
  runtime->start();
  CHECK(runtime->state("org.example.hello") == State::active);
  const hefesto::diag::Diagnostic* d = f.find_code(registry::codes::kLoadDeveloperGrant);
  REQUIRE(d != nullptr);
  CHECK(d->severity == hefesto::diag::Severity::warning);
}

TEST_CASE("rule 1: a plugin outside the host version range is not loaded", kCompat) {
  RuntimeFixture f;
  auto m = RuntimeFixture::plugin("org.example.old", "1.0.0", "old");
  m["hefesto"] = "^2.0.0";
  f.install(kUserRoot, m);
  auto runtime = f.make();
  runtime->start();
  CHECK(runtime->state("org.example.old") == State::discovered);
  CHECK(f.has_code(registry::codes::kDepHostVersion));
}

TEST_CASE("rule 1: a plugin needing a newer API is refused with PLUGIN-LOAD-001", kCompat) {
  RuntimeFixture f;
  auto m = RuntimeFixture::plugin("org.example.new", "1.0.0", "newer");
  m["api"] = {{"major", 1}, {"minorMin", 99}};
  f.install(kUserRoot, m);
  auto runtime = f.make();
  runtime->start();
  const hefesto::diag::Diagnostic* d = f.find_code("PLUGIN-LOAD-001");
  REQUIRE(d != nullptr);
  CHECK(d->text.find("plugin requires API 1.99 or later") != std::string::npos);
}

TEST_CASE("a prefix already used by an active plugin is not loaded twice",
          "[cap:plugin-api][req:Plugin commands in the command API]") {
  RuntimeFixture f;
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.first", "1.0.0", "same"));
  f.install(kUserRoot, RuntimeFixture::plugin("org.example.second", "1.0.0", "same"));
  auto runtime = f.make();
  runtime->start();
  CHECK(runtime->state("org.example.first") == State::active);  // ids in code-point order
  CHECK(runtime->state("org.example.second") == State::verified);
  CHECK(f.has_code(registry::codes::kLoadPrefixTaken));
}

// Regression (CI of PR #198, golden UI-G-081): hefesto-cli held the
// breadcrumb file for every session, so `*files` listed one descriptor more
// than Magic. The host's file is asked for once, when the first native plugin
// loads; until then, and without one, the session writes in memory.
TEST_CASE("The breadcrumb file is opened with the first native plugin only", kCrumbs) {
  RuntimeFixture f;
  MemoryBreadcrumbStore file;
  int asked = 0;
  f.breadcrumbs = [&]() -> BreadcrumbStore* {
    ++asked;
    return &file;
  };
  SECTION("no plugin: never asked") {
    auto runtime = f.make();
    runtime->start();
    CHECK(asked == 0);
    CHECK(runtime->breadcrumb().open("org.example.x", "1.0.0", fault::CallbackKind::command) != fault::Breadcrumb::kNone);
    CHECK_FALSE(fault::Breadcrumb::read_open(file.bytes()).has_value());  // written in memory
  }
  SECTION("only a script plugin: never asked") {
    auto m = RuntimeFixture::plugin("org.example.tclplug", "1.0.0", "tclplug");
    m["kind"] = "script";
    m["entry"] = "main.tcl";
    m.erase("platforms");
    f.install(kUserRoot, m);
    auto runtime = f.make();
    runtime->start();
    CHECK(runtime->state("org.example.tclplug") == State::active);
    CHECK(asked == 0);
  }
  SECTION("two native plugins: asked once, and the session writes there") {
    f.install(kUserRoot, RuntimeFixture::plugin("org.example.a", "1.0.0", "aaa"));
    f.install(kUserRoot, RuntimeFixture::plugin("org.example.b", "1.0.0", "bbb"));
    auto runtime = f.make();
    runtime->start();
    CHECK(runtime->state("org.example.a") == State::active);
    CHECK(runtime->state("org.example.b") == State::active);
    CHECK(asked == 1);
    (void)runtime->breadcrumb().open("org.example.a", "1.0.0", fault::CallbackKind::command);
    REQUIRE(fault::Breadcrumb::read_open(file.bytes()).has_value());
    CHECK(fault::Breadcrumb::read_open(file.bytes())->id == "org.example.a");
  }
  SECTION("a null store: the session stays in memory") {
    f.breadcrumbs = [&]() -> BreadcrumbStore* {
      ++asked;
      return nullptr;
    };
    f.install(kUserRoot, RuntimeFixture::plugin("org.example.a", "1.0.0", "aaa"));
    auto runtime = f.make();
    runtime->start();
    CHECK(asked == 1);
    CHECK(runtime->state("org.example.a") == State::active);
  }
}
