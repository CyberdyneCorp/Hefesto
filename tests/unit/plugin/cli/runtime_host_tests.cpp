// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// plugin_runtime_test_host (m13-plugins round 2, RUNTIME): fixture plugins and
// the posted-mutation sample compiled in as built-ins, loaded by a
// plugin::Runtime attached to a real dispatcher and editor, so the fault
// counter, the long-callback timer, post_command, submit_task and the
// deprecation path run end to end through the C ABI (capability plugin-api,
// Requirements "Fault handling", "Fault counter and breadcrumbs", "Threading
// rules", "Deprecation policy"; tasks 3.5, 10.7, 12.1-12.3).
// Owner: RUNTIME (THREAD and FAULT).

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "bridge/plugin_session.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/plugin/loader/builtin_table.hpp"
#include "hefesto/plugin/registry/runtime.hpp"

extern "C" {
hf_status hf_plugin_entry_badstatus(const hf_host_api* host, hf_plugin_api* out);
hf_status hf_plugin_entry_slow(const hf_host_api* host, hf_plugin_api* out);
hf_status hf_plugin_entry_deprcall(const hf_host_api* host, hf_plugin_api* out);
hf_status hf_plugin_entry_postmut(const hf_host_api* host, hf_plugin_api* out);
}

namespace {

using namespace hefesto;
using plugin::test::has_code;
using plugin::test::PluginSession;

std::string read_file(const std::string& path) {
  std::ifstream in(path);
  std::stringstream text;
  text << in.rdbuf();
  return text.str();
}

struct Builtin {
  std::string manifest_path;
  std::string prefix;
  plugin::loader::EntryFunction entry;
};

/// A plugin::Runtime over `s`'s registry and dispatcher with built-ins.
class Host {
 public:
  Host(PluginSession& s, const std::vector<Builtin>& builtins) {
    for (const auto& b : builtins) {
      manifests_.push_back(std::make_unique<std::string>(read_file(b.manifest_path)));
      prefixes_.push_back(std::make_unique<std::string>(b.prefix));
      rows_.push_back(plugin::loader::BuiltinEntry{*prefixes_.back(), *manifests_.back(), b.entry});
    }
    plugin::Services services;
    services.files = &s.files();
    services.commands = &s.commands();
    services.sink = &sink_;
    services.platform = std::string{plugin::build_platform()};
    services.builtins = rows_;
    services.host_version = *plugin::manifest::SemVer::parse("1.0.0");
    services.store_enabled = [this](std::string_view, bool) {
      ++stored_;
      return hefesto::diag::Status{hefesto::diag::Done{}};
    };
    plugin::Options options;
    options.yes_permissions = std::vector<std::string>{};
    runtime_ = std::make_unique<plugin::Runtime>(std::move(services), std::move(options));
    runtime_->attach(s.dispatcher(), "/work");
    runtime_->start();
  }

  plugin::Runtime& runtime() { return *runtime_; }
  [[nodiscard]] std::size_t count(std::string_view code) const {
    std::size_t n = 0;
    for (const auto& d : sink_.snapshot()) {
      n += d.code == code ? 1U : 0U;
    }
    return n;
  }
  [[nodiscard]] int stored() const { return stored_; }

 private:
  std::vector<std::unique_ptr<std::string>> manifests_;
  std::vector<std::unique_ptr<std::string>> prefixes_;
  std::vector<plugin::loader::BuiltinEntry> rows_;
  diag::CollectingSink sink_;
  int stored_ = 0;
  std::unique_ptr<plugin::Runtime> runtime_;
};

const std::string kFixtures = HEFESTO_PLUGIN_FIXTURE_SOURCE_DIR;
const std::string kSamples = HEFESTO_PLUGIN_SAMPLES_SOURCE_DIR;

Builtin bad_status() {
  return {kFixtures + "/bad_status/plugin.json", "badstatus", &hf_plugin_entry_badstatus};
}

constexpr const char* kBadStatus = "org.example.badstatus";

}  // namespace

TEST_CASE("PLUGIN-FLT-02: five consecutive HF_E_INTERNAL disable the plugin for the session",
          "[cap:plugin-api][req:Fault handling]") {
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  Host host{s, {bad_status()}};
  REQUIRE(host.runtime().state(kBadStatus) == plugin::State::active);
  for (int i = 0; i < 4; ++i) {
    CHECK_FALSE(s.run("badstatus::ret -value -2").ok());
  }
  CHECK(host.runtime().state(kBadStatus) == plugin::State::active);
  const auto fifth = s.run("badstatus::ret -value -2");
  CHECK(has_code(fifth, "PLUGIN-FAULT-001"));  // in the failing command's own result
  // Disabled between commands, for the session only: nothing stored.
  CHECK(host.runtime().state(kBadStatus) == plugin::State::disabled);
  CHECK(host.stored() == 0);
  CHECK_FALSE(s.run("badstatus::ret -value 0").ok());  // the command is gone
}

TEST_CASE("PLUGIN-FLT-02: undocumented statuses count as faults", "[cap:plugin-api][req:Fault counter and breadcrumbs]") {
  PluginSession s;
  Host host{s, {bad_status()}};
  for (const char* value : {"1", "-13", "-99", "-2147483648", "2147483647"}) {
    INFO(value);
    CHECK_FALSE(s.run(std::string{"badstatus::ret -value "} + value).ok());  // never a success
  }
  CHECK(host.runtime().state(kBadStatus) == plugin::State::disabled);
}

TEST_CASE("Success resets the counter (PLUGIN-FLT-03)", "[cap:plugin-api][req:Fault counter and breadcrumbs]") {
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  Host host{s, {bad_status()}};
  for (const char* value : {"-2", "-2", "-2", "-2", "0", "-2", "-2", "-2", "-2"}) {
    (void)s.run(std::string{"badstatus::ret -value "} + value);
  }
  CHECK(host.runtime().state(kBadStatus) == plugin::State::active);
  CHECK(host.count("PLUGIN-FAULT-001") == 0);
}

TEST_CASE("Re-enable after faults (PLUGIN-FLT-04)", "[cap:plugin-api][req:Fault counter and breadcrumbs]") {
  PluginSession s;
  Host host{s, {bad_status()}};
  for (int i = 0; i < 5; ++i) {
    (void)s.run("badstatus::ret -value -2");
  }
  REQUIRE(host.runtime().state(kBadStatus) == plugin::State::disabled);
  REQUIRE(host.runtime().enable(kBadStatus).ok());  // `plugin enable <id>`: init runs again
  CHECK(host.runtime().state(kBadStatus) == plugin::State::active);
  // The counter starts at 0: four more faults leave it active.
  for (int i = 0; i < 4; ++i) {
    (void)s.run("badstatus::ret -value -2");
  }
  CHECK(host.runtime().state(kBadStatus) == plugin::State::active);
  CHECK(s.run("badstatus::ret -value 0").ok());
}

TEST_CASE("PLUGIN-THR-02: a 3 s command handler warns with PLUGIN-PERF-001", "[cap:plugin-api][req:Threading rules]") {
  PluginSession s;
  Host host{s, {{kFixtures + "/slow/plugin.json", "slow", &hf_plugin_entry_slow}}};
  REQUIRE(host.runtime().state("org.example.slow") == plugin::State::active);
  const auto quick = s.run("slow::sleep -ms 10");
  REQUIRE(quick.ok());
  CHECK_FALSE(has_code(quick, "PLUGIN-PERF-001"));
  const auto slow = s.run("slow::sleep -ms 3000");
  REQUIRE(slow.ok());
  CHECK(has_code(slow, "PLUGIN-PERF-001"));
}

TEST_CASE("A plugin's running tasks are cancelled and joined when it is disabled",
          "[cap:plugin-api][req:Threading rules]") {
  PluginSession s;
  Host host{s, {{kFixtures + "/slow/plugin.json", "slow", &hf_plugin_entry_slow}}};
  REQUIRE(s.run("slow::task -ms 60000").ok());  // would run a minute
  REQUIRE(host.runtime().disable("org.example.slow").ok());  // returns once the task stopped
  CHECK(host.runtime().state("org.example.slow") == plugin::State::disabled);
}

TEST_CASE("PLUGIN-VER-03: a deprecated function is reported once per plugin, function and session",
          "[cap:plugin-api][req:Deprecation policy]") {
  PluginSession s;
  Host host{s, {{kFixtures + "/deprecated_caller/plugin.json", "deprcall", &hf_plugin_entry_deprcall}}};
  const auto r = s.run("deprcall::call -times 10000");
  REQUIRE(r.ok());
  CHECK(r.value.to_string() == "10000");
  CHECK(s.run("deprcall::call -times 5").ok());
  CHECK(host.count("PLUGIN-DEPR-001") == 1);
}

TEST_CASE("Posted command (PLUGIN-THR-01) with posted-mutation", "[cap:plugin-api][req:Threading rules]") {
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  Host host{s, {{kSamples + "/posted-mutation/plugin.json", "postmut", &hf_plugin_entry_postmut}}};
  REQUIRE(host.runtime().state("org.hefesto.samples.posted-mutation") == plugin::State::active);
  s.edit_new("top");
  s.ok("box values 0 0 10 10");
  const std::string before = s.paint("top");
  const auto logged = s.log().history().size();
  const auto r = s.run("postmut::demo -layer metal1");
  REQUIRE(r.ok());
  CHECK(r.value.to_string() == "-6 0");  // run_command refused on the worker, post_command accepted
  // The paint ran on the command thread right after the command, as its own
  // logged command and undo step.
  CHECK(s.paint("top") != before);
  const auto history = s.log().history();
  REQUIRE(history.size() == logged + 2);
  CHECK(history[logged] == "postmut::demo -layer metal1");
  CHECK(history[logged + 1] == "paint metal1");
  s.ok("undo");
  CHECK(s.paint("top") == before);
}
