// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// plugin_fixture_test_host (m13-plugins task 28.1, round-1 integration): the
// fixture plugins of tests/unit/plugin/fixtures, compiled in as built-ins,
// loaded by a plugin::Runtime attached to a real dispatcher and editor, so
// LOADER (lifecycle), ABI (negotiation), CMD (register_command, the
// handler, undo) and IO (register_importer) run together through the C ABI.
// Owner: INTEGRATION.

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
hf_status hf_plugin_entry_viafix(const hf_host_api* host, hf_plugin_api* out);
hf_status hf_plugin_entry_undecl(const hf_host_api* host, hf_plugin_api* out);
hf_status hf_plugin_entry_many(const hf_host_api* host, hf_plugin_api* out);
hf_status hf_plugin_entry_foreign(const hf_host_api* host, hf_plugin_api* out);
}

namespace {

using namespace hefesto;
using plugin::test::has_code;
using plugin::test::PluginSession;

std::string read_manifest(const std::string& fixture) {
  std::ifstream in(std::string{HEFESTO_PLUGIN_FIXTURE_SOURCE_DIR} + "/" + fixture + "/plugin.json");
  std::stringstream text;
  text << in.rdbuf();
  return text.str();
}

/// A plugin::Runtime over `s`'s registry and dispatcher, with the listed
/// fixtures as built-ins (trust hefesto, so no developer mode is needed).
class FixtureHost {
 public:
  FixtureHost(PluginSession& s, std::vector<std::pair<std::string, plugin::loader::EntryFunction>> fixtures) {
    for (const auto& [name, entry] : fixtures) {
      manifests_.push_back(std::make_unique<std::string>(read_manifest(name)));
      std::string prefix = name == "undeclared" ? "undecl" : name == "many_commands" ? "many"
                                                         : name == "foreign_build_id" ? "foreign"
                                                                                      : name;
      prefixes_.push_back(std::make_unique<std::string>(std::move(prefix)));
      rows_.push_back(plugin::loader::BuiltinEntry{*prefixes_.back(), *manifests_.back(), entry});
    }
    plugin::Services services;
    services.files = &s.files();
    services.commands = &s.commands();
    services.sink = &sink_;
    services.platform = std::string{plugin::build_platform()};
    services.builtins = rows_;
    services.host_version = *plugin::manifest::SemVer::parse("1.0.0");
    plugin::Options options;
    options.yes_permissions = std::vector<std::string>{};
    runtime_ = std::make_unique<plugin::Runtime>(std::move(services), std::move(options));
    runtime_->attach(s.dispatcher(), "/work");
    runtime_->start();
    for (const auto& d : sink_.snapshot()) {
      UNSCOPED_INFO(d.code << ": " << d.text);
    }
  }

  plugin::Runtime& runtime() { return *runtime_; }
  bool emitted(std::string_view code) const {
    for (const auto& d : sink_.snapshot()) {
      if (d.code == code) {
        return true;
      }
    }
    return false;
  }

 private:
  std::vector<std::unique_ptr<std::string>> manifests_;
  std::vector<std::unique_ptr<std::string>> prefixes_;
  std::vector<plugin::loader::BuiltinEntry> rows_;
  diag::CollectingSink sink_;
  std::unique_ptr<plugin::Runtime> runtime_;
};

}  // namespace

TEST_CASE("Undeclared extension point through the runtime", "[cap:plugin-api][req:Extension points]") {
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  FixtureHost host{s, {{"undeclared", &hf_plugin_entry_undecl}}};
  REQUIRE(host.runtime().state("org.example.undeclared") == plugin::State::active);
  CHECK(host.emitted("PLUGIN-REG-001"));
  const auto status = s.run("undecl::status");
  REQUIRE(status.ok());
  CHECK(status.value.to_string() == "-4");  // HF_E_UNDECLARED; the command itself stayed registered
  CHECK(s.formats().find_importer("undecl.fmt") == nullptr);
  CHECK(host.runtime().formats().find_importer("undecl.fmt") == nullptr);
}

TEST_CASE("Too many commands through the runtime", "[cap:plugin-api][req:Plugin input limits]") {
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  FixtureHost host{s, {{"many_commands", &hf_plugin_entry_many}}};
  REQUIRE(host.runtime().state("org.example.manycmds") == plugin::State::active);
  CHECK(s.run("many::c0000").value.to_string() == "-8");  // the 1025th registration: HF_E_LIMIT
  CHECK(s.run("many::c0001").value.to_string() == "1024");
  CHECK(s.run("many::c1023").ok());
  CHECK_FALSE(s.run("many::c1024").ok());
}

TEST_CASE("Plugin built from another provisional header through the runtime",
          "[cap:plugin-api][req:Provisional API before Desktop 1.0]") {
  PluginSession s;
  FixtureHost host{s, {{"foreign_build_id", &hf_plugin_entry_foreign}}};
  CHECK(host.runtime().state("org.example.foreign") == plugin::State::failed);
  CHECK(host.emitted("PLUGIN-LOAD-001"));
  CHECK_FALSE(s.run("foreign::ran").ok());  // init never ran
}

TEST_CASE("Plugin command is one undo step through the runtime",
          "[cap:plugin-api][req:Plugin commands in the command API]") {
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  FixtureHost host{s, {{"viafix", &hf_plugin_entry_viafix}}};
  REQUIRE(host.runtime().state("org.example.viafix") == plugin::State::active);
  s.edit_new("top");
  const std::string before = s.paint("top");
  const auto history = s.log().history().size();
  s.ok("viafix::stitch -layer metal1");
  CHECK(s.paint("top") != before);
  CHECK(s.log().history().size() == history + 1);
  CHECK(s.log().history().back() == "viafix::stitch -pitch 0.34 -layer metal1");
  s.ok("undo");
  CHECK(s.paint("top") == before);

  // A failing command leaves the layout unchanged.
  const auto failed = s.run("viafix::stitch_fail -after 3 -layer metal1");
  CHECK_FALSE(failed.ok());
  CHECK(has_code(failed, "VIAFIX-STITCH-001"));
  CHECK(s.paint("top") == before);

  // Disabling removes the commands; enabling brings them back in-process.
  REQUIRE(host.runtime().disable("org.example.viafix").ok());
  CHECK_FALSE(s.run("viafix::calls").ok());
  REQUIRE(host.runtime().enable("org.example.viafix").ok());
  CHECK(s.run("viafix::calls").ok());
}

// PLUGIN-THR-03 end to end (golden case replay, m13-plugins round 2
// integration): a plugin command nests itself through run_command; 16 nested
// levels run, the 17th returns HF_E_RECURSION and the outer command fails.
TEST_CASE("Nesting through run_command stops at 16 levels through the runtime (PLUGIN-THR-03)",
          "[cap:plugin-api][req:Threading rules]") {
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  FixtureHost host{s, {{"viafix", &hf_plugin_entry_viafix}}};
  REQUIRE(host.runtime().state("org.example.viafix") == plugin::State::active);
  s.edit_new("top");
  const std::string before = s.paint("top");
  CHECK(s.run("viafix::recurse -depth 16").ok());
  const auto deep = s.run("viafix::recurse -depth 17");
  CHECK_FALSE(deep.ok());
  CHECK(s.paint("top") == before);
}
