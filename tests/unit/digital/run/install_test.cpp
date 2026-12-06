// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Installations, the version query, the tested set, pdk_hashes.yaml and the
// login environment (openspec/changes/m10-digital-flow tasks 9.1, 9.2, 9.3;
// Q-DIGITAL-19, -24, -25).
//
// Owner: RUN.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>

#include "hefesto/app/settings_layers.hpp"
#include "hefesto/digital/install/install.hpp"
#include "run/run_fixture.hpp"

namespace digital = hefesto::digital;
namespace install = hefesto::digital::install;
namespace run = hefesto::digital::run;
using hefesto::digital::test::RunWorld;
using hefesto::digital::test::ScriptedHost;
using hefesto::digital::test::write_file;

TEST_CASE("Version recorded", "[cap:digital-flow-run][req:Flow installation]") {
  RunWorld w;
  w.host->answer("3.0.17\n");
  auto version = install::query_version(*w.host, w.fs, *w.pacer, digital::test::native_install(), {},
                                        w.scratch.dir / "q");
  REQUIRE(version.ok());
  CHECK(version.value() == "3.0.17");
  REQUIRE(w.host->starts.size() == 1);
  CHECK(w.host->starts[0].argv == std::vector<std::string>{"/opt/ll/bin/librelane", "--bare-version"});
  CHECK(w.host->starts[0].stderr_path.has_value());
}

TEST_CASE("Version query failures mark the installation unusable", "[cap:digital-flow-run][req:Flow installation]") {
  RunWorld w;
  w.host->answer("", "Traceback: no module named librelane\n");
  auto empty = install::query_version(*w.host, w.fs, *w.pacer, digital::test::native_install(), {}, w.scratch.dir);
  REQUIRE_FALSE(empty.ok());
  CHECK(empty.error().code == "DIGITAL-RUN-002");
  CHECK(empty.error().text.find("no module named librelane") != std::string::npos);  // standard error included

  w.host->query_polls = -1;  // never answers: the 60 s timeout, on the injected pacer
  const auto before = w.pacer->now();
  auto hung = install::query_version(*w.host, w.fs, *w.pacer, digital::test::native_install(), {}, w.scratch.dir);
  REQUIRE_FALSE(hung.ok());
  CHECK(hung.error().text.find("60 s") != std::string::npos);
  CHECK(w.pacer->now() - before >= std::chrono::seconds{60});
  CHECK(w.host->signals.back() == run::Signal::kill);
}

TEST_CASE("Untested version", "[cap:digital-flow-run][req:Flow installation]") {
  RunWorld w;
  w.host->answer("3.1.0\n");
  REQUIRE(w.launch().ok());
  REQUIRE(std::count(w.asked.begin(), w.asked.end(), "DIGITAL-RUN-003") == 1);
  CHECK(install::untested_confirmed(w.settings, "ll", "3.1.0"));
  run::flow_runtime().remove_active(w.design);
  w.asked.clear();
  REQUIRE(w.launch().ok());  // confirmed once per installation and version
  CHECK(std::count(w.asked.begin(), w.asked.end(), "DIGITAL-RUN-003") == 0);

  run::flow_runtime().remove_active(w.design);
  RunWorld other;  // a declined confirmation starts nothing
  other.answer = false;
  other.host->answer("3.2.0\n");
  auto refused = other.prepare();
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == "DIGITAL-RUN-003");
  CHECK(refused.error().text.find("3.2.0") != std::string::npos);
  CHECK(refused.error().text.find("3.0.17") != std::string::npos);  // both versions named
  CHECK(other.host->flow_starts() == 0);
}

TEST_CASE("The tested set compares byte for byte", "[cap:digital-flow-run][req:Flow installation]") {
  CHECK(install::is_tested("3.0.17"));
  CHECK_FALSE(install::is_tested("3.0.17 "));
  CHECK_FALSE(install::is_tested("v3.0.17"));
  CHECK(install::tested_versions() == std::vector<std::string_view>{"3.0.17"});
}

TEST_CASE("Installations live in the user layer only", "[cap:digital-flow-run][req:Flow installation]") {
  hefesto::app::SettingsStack stack;
  install::Installation nix{"n", install::LaunchMode::nix, "github:librelane/librelane/3.0.17", {{"A", "1"}}, "", ""};
  install::write_installations(stack, {digital::test::native_install(), nix});
  auto read = install::read_installations(stack);
  REQUIRE(read.ok());
  REQUIRE(read.value().size() == 2);
  CHECK(read.value()[1] == nix);
  hefesto::app::SettingsStack project_only;
  project_only.set(hefesto::app::SettingLayer::project, install::kInstallationsSetting,
                   install::installations_json({nix}));
  CHECK(install::read_installations(project_only).value().empty());  // never from a project
  hefesto::app::SettingsStack broken;
  broken.set(hefesto::app::SettingLayer::user, install::kInstallationsSetting, "[{\"name\": 1}]");
  CHECK(install::read_installations(broken).error().code == "DIGITAL-RUN-002");
  run::RunLimits small;
  small.installations = 1;
  CHECK(install::read_installations(stack, small).error().code == "DIGITAL-RUN-018");
}

TEST_CASE("Installations persist to the preferences file", "[cap:digital-flow-run][req:Flow installation]") {
  RunWorld w;
  const auto prefs = w.scratch.dir / "p" / "preferences.json";
  write_file(prefs, "{\"units\": \"microns\"}\n");
  REQUIRE(install::persist_user_settings(w.fs, prefs, w.settings).ok());
  hefesto::app::SettingsStack loaded;
  REQUIRE(hefesto::app::load_preferences(w.fs, prefs, loaded).ok());
  CHECK(loaded.value_in(hefesto::app::SettingLayer::user, "units") == "microns");  // other values untouched
  CHECK(install::read_installations(loaded).value().size() == 1);
}

TEST_CASE("Launch prefixes of the three modes", "[cap:digital-flow-run][req:Launch]") {
  install::Installation inst = digital::test::native_install();
  CHECK(install::launch_prefix(inst, {"/w"}) == std::vector<std::string>{"/opt/ll/bin/librelane"});
  inst.mode = install::LaunchMode::nix;
  inst.target = "github:librelane/librelane";
  CHECK(install::launch_prefix(inst, {}) ==
        std::vector<std::string>{"nix", "run", "github:librelane/librelane", "--"});
  inst.mode = install::LaunchMode::container;
  inst.target = "/opt/ll/bin/librelane";
  CHECK(install::launch_prefix(inst, {"/w", "/pdks"}) ==
        std::vector<std::string>{"/opt/ll/bin/librelane", "--container-mount", "/w", "--container-mount", "/pdks",
                                 "--containerized"});
}

TEST_CASE("pdk_hashes.yaml discovery and parsing", "[cap:digital-flow-run][req:PDK selection through the PDK manager]") {
  RunWorld w;
  const auto exe = w.scratch.dir / "venv" / "bin" / "librelane";
  write_file(exe, "#!/bin/sh\n");
  const auto hashes = w.scratch.dir / "venv" / "lib" / "python3.12" / "site-packages" / "librelane" /
                      "pdk_hashes.yaml";
  write_file(hashes, "# expected PDKs\nsky130: 8afc8346a57fe1ab7934ba5a6056ea8b43078e71\ngf180mcu: 'abc1234'\n");
  install::Installation inst = digital::test::native_install(exe.string());
  const auto found = install::find_pdk_hashes(inst, w.fs);
  REQUIRE(found.has_value());
  CHECK(std::filesystem::equivalent(*found, hashes));
  const auto parsed = install::parse_pdk_hashes(w.fs.read(hashes).value());
  CHECK(parsed.at("sky130") == "8afc8346a57fe1ab7934ba5a6056ea8b43078e71");
  CHECK(parsed.at("gf180mcu") == "abc1234");
  inst.pdk_hashes = (w.scratch.dir / "missing.yaml").string();
  CHECK_FALSE(install::find_pdk_hashes(inst, w.fs).has_value());  // a configured path is not second-guessed
  inst.mode = install::LaunchMode::nix;
  inst.pdk_hashes.clear();
  CHECK_FALSE(install::find_pdk_hashes(inst, w.fs).has_value());
}

TEST_CASE("Login environment from env -0, fallback with DIGITAL-RUN-024", "[cap:digital-flow-run][req:Launch]") {
  RunWorld w;
  static constexpr char kEnv[] = "PATH=/nix/var/nix/profiles/default/bin:/usr/bin\0HOME=/home/u\0";
  w.host->answer(std::string{kEnv, sizeof kEnv - 1});
  auto env = install::capture_login_environment(*w.host, w.fs, *w.pacer, "/bin/zsh", w.scratch.dir / "l");
  REQUIRE(env.ok());
  CHECK(env.value().at("PATH") == "/nix/var/nix/profiles/default/bin:/usr/bin");
  CHECK(w.host->starts.back().argv == std::vector<std::string>{"/bin/zsh", "-l", "-c", "env -0"});

  w.host->query_polls = -1;  // DF-RUN-16: a shell that hangs
  const auto before = w.pacer->now();
  auto hung = install::capture_login_environment(*w.host, w.fs, *w.pacer, "", w.scratch.dir / "l");
  REQUIRE_FALSE(hung.ok());
  CHECK(hung.error().code == "DIGITAL-RUN-024");
  CHECK(w.pacer->now() - before >= std::chrono::seconds{10});
  CHECK(w.host->starts.back().argv.front() == "/bin/sh");  // no $SHELL: /bin/sh

  w.host->query_polls = 1;
  w.host->answer(std::string(2 * 1024 * 1024, 'x'));
  CHECK(install::capture_login_environment(*w.host, w.fs, *w.pacer, "/bin/sh", w.scratch.dir / "l").error().code ==
        "DIGITAL-RUN-018");
}

TEST_CASE("The runtime falls back to its own environment", "[cap:digital-flow-run][req:Launch]") {
  RunWorld w;
  run::FlowRuntime runtime;
  runtime.set_host(w.host);
  runtime.set_pacer(w.pacer);
  runtime.scratch = w.scratch.dir / "s";
  w.host->answer("");  // the login shell printed nothing
  std::vector<hefesto::diag::Diagnostic> notes;
  const run::Environment env = runtime.login_environment(w.fs, notes);
  CHECK(env == w.host->own);
  CHECK(std::any_of(notes.begin(), notes.end(), [](const auto& d) { return d.code == "DIGITAL-RUN-024"; }));
  const std::size_t shells = w.host->starts.size();
  (void)runtime.login_environment(w.fs, notes);
  CHECK(w.host->starts.size() == shells);  // once per session
}
