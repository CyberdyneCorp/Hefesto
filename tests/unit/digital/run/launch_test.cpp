// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// PDK selection, tags and the argument vector (openspec/changes/m10-digital-flow
// tasks 9.2, 9.3; Q-DIGITAL-2, -25).
//
// Owner: RUN.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/digital/run/launch.hpp"
#include "run/run_fixture.hpp"

namespace digital = hefesto::digital;
namespace install = hefesto::digital::install;
namespace run = hefesto::digital::run;
using hefesto::digital::test::local_time;
using hefesto::digital::test::RunWorld;

namespace {

run::PdkChoice sky130_choice() {
  return run::PdkChoice{"/home/u/.hefesto/pdks", "sky130", "sky130A", "sky130_fd_sc_hd", "8afc8346", std::nullopt};
}

run::RunRequest spm_request() {
  run::RunRequest r;
  r.design_dir = "/w/spm";
  r.config_file = "/w/spm/config.yaml";
  r.tag = run::format_tag(local_time(2026, 11, 6, 14, 3, 9));
  return r;
}

}  // namespace

TEST_CASE("Argument vector for a native run", "[cap:digital-flow-run][req:Launch]") {
  auto launch = run::build_launch(digital::test::native_install(), spm_request(), sky130_choice(),
                                  run::Environment{{"PATH", "/usr/bin"}});
  REQUIRE(launch.ok());
  CHECK(launch.value().argv == std::vector<std::string>{"/opt/ll/bin/librelane", "--manual-pdk", "--pdk-root",
                                                        "/home/u/.hefesto/pdks", "--pdk", "sky130A", "--scl",
                                                        "sky130_fd_sc_hd", "--run-tag", "RUN_2026-11-06_14-03-09",
                                                        "/w/spm/config.yaml"});
  CHECK(launch.value().working_directory == "/w/spm");
  CHECK(launch.value().environment.at("PDK_ROOT") == "/home/u/.hefesto/pdks");
  CHECK(launch.value().environment.at("PDK") == "sky130A");
  CHECK(launch.value().environment.at("PATH") == "/usr/bin");
}

TEST_CASE("Argument vector order with flow, steps, jobs and overrides", "[cap:digital-flow-run][req:Launch]") {
  install::Installation inst = digital::test::native_install();
  inst.overrides = {{"PATH", "/opt/ll/bin"}, {"OPENLANE_X", "1"}};
  run::RunRequest r = spm_request();
  r.flow = "Classic";
  r.steps.from = "Yosys.Synthesis";
  r.steps.to = "OpenROAD.GlobalRouting";
  r.steps.skip = {"OpenROAD.CTS", "Odb.ManualMacroPlacement"};
  r.steps.only = "Magic.DRC";
  r.jobs = 4;
  run::PdkChoice pdk = sky130_choice();
  pdk.scl.clear();
  auto launch = run::build_launch(inst, r, pdk, run::Environment{{"PATH", "/usr/bin"}});
  REQUIRE(launch.ok());
  CHECK(launch.value().argv ==
        std::vector<std::string>{"/opt/ll/bin/librelane", "--manual-pdk", "--pdk-root", "/home/u/.hefesto/pdks",
                                 "--pdk", "sky130A", "--run-tag", "RUN_2026-11-06_14-03-09", "--flow", "Classic",
                                 "--from", "Yosys.Synthesis", "--to", "OpenROAD.GlobalRouting", "--skip",
                                 "OpenROAD.CTS", "--skip", "Odb.ManualMacroPlacement", "--only", "Magic.DRC", "-j",
                                 "4", "/w/spm/config.yaml"});
  CHECK(launch.value().environment.at("PATH") == "/opt/ll/bin");  // overrides win over the login environment
  CHECK(launch.value().environment.at("OPENLANE_X") == "1");
  r.tag = "../escape";
  CHECK_FALSE(run::build_launch(inst, r, pdk, {}).ok());
}

TEST_CASE("Container mounts: design, PDK root and outside macro folders only", "[cap:digital-flow-run][req:Consent and isolation]") {
  install::Installation inst = digital::test::native_install();
  inst.mode = install::LaunchMode::container;
  run::RunRequest r = spm_request();
  r.macro_dirs = {"/w/spm/blocks/ctrl/gds", "/lib/macros/sram", "/lib/macros/sram", "/home/u/.hefesto/pdks"};
  auto launch = run::build_launch(inst, r, sky130_choice(), {});
  REQUIRE(launch.ok());
  const std::vector<std::string> head(launch.value().argv.begin(), launch.value().argv.begin() + 8);
  CHECK(head == std::vector<std::string>{"/opt/ll/bin/librelane", "--container-mount", "/w/spm", "--container-mount",
                                         "/home/u/.hefesto/pdks", "--container-mount", "/lib/macros/sram",
                                         "--containerized"});
}

TEST_CASE("Tag collision", "[cap:digital-flow-run][req:Launch]") {
  RunWorld w;
  const auto runs = w.design / "runs";
  CHECK(run::next_tag(w.clock, runs, w.fs).value() == "RUN_2026-11-06_14-03-09");
  std::filesystem::create_directories(runs / "RUN_2026-11-06_14-03-09");
  CHECK(run::next_tag(w.clock, runs, w.fs).value() == "RUN_2026-11-06_14-03-09_2");
  std::filesystem::create_directories(runs / "RUN_2026-11-06_14-03-09_2");
  CHECK(run::next_tag(w.clock, runs, w.fs).value() == "RUN_2026-11-06_14-03-09_3");
  run::RunLimits small;
  small.tag_suffixes = 1;
  CHECK(run::next_tag(w.clock, runs, w.fs, small).error().code == "DIGITAL-RUN-018");
}

TEST_CASE("PDK version mismatch", "[cap:digital-flow-run][req:PDK selection through the PDK manager]") {
  const run::PdkInventory store = digital::test::sky130_store("/pdks", "0fe599b2afb6708d281543108caf8310912f54af");
  const std::map<std::string, std::string> hashes{{"sky130", "8afc8346a57fe1ab7934ba5a6056ea8b43078e71"}};
  auto selected = run::select_pdk(store, "sky130A", "", "", hashes);
  REQUIRE(selected.ok());
  REQUIRE(selected.value().confirm.size() == 1);
  const auto& warning = selected.value().confirm.front();
  CHECK(warning.code == "DIGITAL-RUN-005");
  CHECK(warning.text.find("0fe599b2") != std::string::npos);
  CHECK(warning.text.find("8afc8346") != std::string::npos);
  CHECK(selected.value().choice.store_commit == "0fe599b2afb6708d281543108caf8310912f54af");
  CHECK(selected.value().choice.expected_commit == "8afc8346a57fe1ab7934ba5a6056ea8b43078e71");

  RunWorld w;  // launched only after confirmation; both commits recorded
  w.pdks = store;
  const auto exe = w.scratch.dir / "venv" / "bin" / "librelane";
  digital::test::write_file(exe, "");
  digital::test::write_file(w.scratch.dir / "venv" / "lib" / "python3.11" / "site-packages" / "librelane" /
                                "pdk_hashes.yaml",
                            "sky130: 8afc8346a57fe1ab7934ba5a6056ea8b43078e71\n");
  install::write_installations(w.settings, {digital::test::native_install(exe.string())});
  w.answer = false;
  auto refused = w.prepare();
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == "DIGITAL-RUN-005");
  w.answer = true;
  auto prepared = w.prepare();
  REQUIRE(prepared.ok());
  CHECK(prepared.value().record.pdk.store_commit == "0fe599b2afb6708d281543108caf8310912f54af");
  CHECK(prepared.value().record.pdk.expected_commit == "8afc8346a57fe1ab7934ba5a6056ea8b43078e71");
}

TEST_CASE("PDK not installed", "[cap:digital-flow-run][req:PDK selection through the PDK manager]") {
  const run::PdkInventory store = digital::test::sky130_store("/pdks");
  auto missing = run::select_pdk(store, "gf180mcuD", "", "", std::nullopt);
  REQUIRE_FALSE(missing.ok());
  CHECK(missing.error().code == "DIGITAL-RUN-004");
  CHECK(missing.error().text.find("PDK manager") != std::string::npos);  // the install offer
  CHECK(run::select_pdk(store, "sky130A", "sky130_fd_sc_hs", "", std::nullopt).error().code == "DIGITAL-RUN-004");
  run::PdkInventory two = store;
  two.entries.push_back(run::PdkVariantEntry{"sky130", "sky130A", "1111111aaaa", false, {"sky130_fd_sc_hd"}});
  CHECK(run::select_pdk(two, "sky130A", "", "1111111", std::nullopt).error().code == "DIGITAL-RUN-025");
  RunWorld w;
  w.pdks = store;
  run::LaunchOptions gf;
  gf.pdk = "gf180mcuD";
  auto refused = w.prepare(gf);
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == "DIGITAL-RUN-004");
  CHECK(w.host->flow_starts() == 0);
}

TEST_CASE("Unknown expected commit is an information note", "[cap:digital-flow-run][req:PDK selection through the PDK manager]") {
  auto selected = run::select_pdk(digital::test::sky130_store("/pdks"), "sky130A", "", "", std::nullopt);
  REQUIRE(selected.ok());
  CHECK(selected.value().confirm.empty());
  REQUIRE(selected.value().notes.size() == 1);
  CHECK(selected.value().notes.front().severity == hefesto::diag::Severity::info);
  CHECK_FALSE(selected.value().choice.expected_commit.has_value());
}
