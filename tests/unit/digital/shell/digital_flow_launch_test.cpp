// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The installations sheet, the launch sheet and the consent dialog
// (openspec/changes/m10-digital-flow task 10.3) over a fake RUN service
// that records every start: no process starts before consent.
//
// Owner: SHELL.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <thread>
#include <vector>

#include "fake_flow_service.hpp"
#include "hefesto/shell/digital_flow_launch_model.hpp"

namespace sd = hefesto::shell::digital;
using sd::test::FakeFlowRunService;

#define INSTALL_REQ "[cap:digital-flow-run][req:Flow installation]"
#define LAUNCH_REQ "[cap:digital-flow-run][req:Launch]"
#define CONSENT_REQ "[cap:digital-flow-run][req:Consent and isolation]"
#define PDK_REQ "[cap:digital-flow-run][req:PDK selection through the PDK manager]"

namespace {

void run_service(FakeFlowRunService& s) {
  sd::Installation tested{"ll-3.0.17", sd::InstallMode::native, "/opt/ll/bin/librelane", "3.0.17", true, true, false, {}};
  sd::Installation newer{"ll-3.1.0", sd::InstallMode::nix, "github:librelane/librelane", "3.1.0", true, false, false, {}};
  sd::Installation broken{"broken", sd::InstallMode::container, "/opt/x/librelane", "", false, false, false,
                          {sd::Finding{"DIGITAL-RUN-002", sd::Severity::error, "--bare-version failed: no such file"}}};
  s.installs = {tested, newer, broken};
  s.pdk_list = {sd::PdkOption{"sky130A", "0fe599b2", {"sky130_fd_sc_hd", "sky130_fd_sc_hs"}, true},
                sd::PdkOption{"gf180mcuD", "", {}, false}};
  s.step_list = {"Verilator.Lint", "Yosys.Synthesis", "OpenROAD.GlobalRouting", "Magic.DRC"};
}

}  // namespace

TEST_CASE("installations sheet: mode, version and tested state; a failed query shows its standard error",
          INSTALL_REQ) {
  FakeFlowRunService s;
  run_service(s);
  sd::DigitalJobHost host;
  sd::DigitalFlowInstallationsModel m(s, host);
  m.refresh();
  const auto rows = m.rows();
  REQUIRE(rows.size() == 3);
  CHECK(rows[0].state == "● tested");
  CHECK(rows[0].version == "3.0.17");
  CHECK(rows[1].mode == "nix");
  CHECK(rows[1].state == "▲ untested");
  CHECK(rows[2].state == "■ unusable");
  CHECK(rows[2].version == "unknown");
  m.select("broken");
  REQUIRE(m.finding_lines().size() == 1);
  CHECK(m.finding_lines()[0].find("DIGITAL-RUN-002") != std::string::npos);
}

TEST_CASE("Version recorded: the version query runs on the job host off the UI thread", INSTALL_REQ) {
  FakeFlowRunService s;
  run_service(s);
  s.installs[2].version.clear();
  sd::Installation fixed = s.installs[2];
  fixed.version = "3.0.17";
  fixed.usable = true;
  fixed.tested = true;
  fixed.findings.clear();
  s.versions["broken"] = fixed;
  sd::DigitalJobHost host;
  sd::DigitalFlowInstallationsModel m(s, host);
  m.refresh();
  m.select("broken");
  REQUIRE(m.check_version());
  CHECK(m.checking());
  CHECK(m.rows()[2].version == "checking…");
  host.wait();
  CHECK_FALSE(m.checking());
  CHECK(m.rows()[2].version == "3.0.17");
  CHECK(m.rows()[2].state == "● tested");
}

TEST_CASE("launch sheet defaults and the argument vector shown before the first launch", LAUNCH_REQ) {
  FakeFlowRunService s;
  run_service(s);
  sd::DigitalFlowLaunchModel m(s);
  m.open("/w/spm", "config.yaml");
  CHECK(m.request().installation == "ll-3.0.17");
  CHECK(m.request().pdk == "sky130A");
  CHECK(m.request().scl == "sky130_fd_sc_hd");
  CHECK(m.argv_text() ==
        "/opt/ll/bin/librelane --manual-pdk --pdk-root /home/u/.hefesto/pdks --pdk sky130A --scl sky130_fd_sc_hd "
        "--run-tag RUN_2026-11-06_14-03-09 /w/spm/config.yaml");
  CHECK(m.set_step_range("Yosys.Synthesis", "OpenROAD.GlobalRouting"));
  CHECK_FALSE(m.set_step_range("Magic.DRC", "Yosys.Synthesis"));  // from after to
  CHECK_FALSE(m.set_step_range("Nope", ""));
  CHECK(m.set_jobs("4"));
  CHECK_FALSE(m.set_jobs("0"));
  CHECK_FALSE(m.set_jobs("four"));
  CHECK(m.argv_text().find("--from Yosys.Synthesis --to OpenROAD.GlobalRouting -j 4") != std::string::npos);
  CHECK(m.set_scl("sky130_fd_sc_hs"));
  CHECK_FALSE(m.set_scl("gf180mcu_fd_sc_mcu7t5v0"));
  CHECK(m.can_run());
  CHECK(sd::argv_line({"a b", "it's"}) == "'a b' 'it'\\''s'");
}

TEST_CASE("PDK not installed: the preview's error blocks Run", PDK_REQ) {
  FakeFlowRunService s;
  run_service(s);
  s.pdk_list = {sd::PdkOption{"gf180mcuD", "", {}, false}};
  sd::DigitalFlowLaunchModel m(s);
  m.open("/w/spm", "config.yaml");
  CHECK_FALSE(m.can_run());
  REQUIRE_FALSE(m.finding_lines().empty());
  CHECK(m.finding_lines()[0].find("DIGITAL-RUN-025") != std::string::npos);
  CHECK(m.run() == sd::LaunchPhase::editing);
  CHECK(s.starts.empty());
}

TEST_CASE("First run asks for consent: the process starts only when the user accepts", CONSENT_REQ) {
  FakeFlowRunService s;
  run_service(s);
  sd::DigitalFlowLaunchModel m(s);
  m.open("/w/spm", "config.yaml");
  REQUIRE(m.run() == sd::LaunchPhase::consent);
  CHECK(s.starts.empty());  // nothing before consent
  const auto dialog = m.consent_dialog();
  REQUIRE(dialog.has_value());
  CHECK(dialog->title == "Run LibreLane on spm?");
  CHECK(dialog->facts[0] == "Executable: /opt/ll/bin/librelane");
  CHECK(dialog->facts[1] == "Version: 3.0.17");
  CHECK(dialog->facts[3].find("--run-tag RUN_2026-11-06_14-03-09") != std::string::npos);
  CHECK(dialog->statement.find("with your permissions") != std::string::npos);
  m.decline();
  CHECK(m.phase() == sd::LaunchPhase::editing);
  CHECK(s.starts.empty());  // declining starts nothing
  CHECK(s.consented.empty());
  REQUIRE(m.run() == sd::LaunchPhase::consent);
  REQUIRE(m.accept_consent() == sd::LaunchPhase::started);
  REQUIRE(s.starts.size() == 1);
  CHECK(s.consented.count("3.0.17|/w/spm") == 1);
  REQUIRE(m.started().has_value());
  CHECK(m.started()->tag == "RUN_2026-11-06_14-03-09");
}

TEST_CASE("consent recorded for the version and design: the next run starts without asking", CONSENT_REQ) {
  FakeFlowRunService s;
  run_service(s);
  s.consented.insert("3.0.17|/w/spm");
  sd::DigitalFlowLaunchModel m(s);
  m.open("/w/spm", "config.yaml");
  CHECK(m.run() == sd::LaunchPhase::started);
  CHECK(s.starts.size() == 1);
  sd::DigitalFlowLaunchModel other(s);
  other.open("/w/other", "config.json");  // another design asks again
  CHECK(other.run() == sd::LaunchPhase::consent);
  CHECK(s.starts.size() == 1);
}

TEST_CASE("Untested version: the warning names both versions, then consent, then the start", INSTALL_REQ) {
  FakeFlowRunService s;
  run_service(s);
  sd::DigitalFlowLaunchModel m(s);
  m.open("/w/spm", "config.yaml");
  REQUIRE(m.set_installation("ll-3.1.0"));
  REQUIRE(m.run() == sd::LaunchPhase::untested_warning);
  CHECK(m.untested_text().find("3.1.0") != std::string::npos);
  CHECK(m.untested_text().find("tested: 3.0.17") != std::string::npos);
  CHECK(s.starts.empty());
  REQUIRE(m.confirm_untested() == sd::LaunchPhase::consent);
  CHECK(s.confirmations.size() == 1);
  CHECK(s.starts.empty());
  REQUIRE(m.accept_consent() == sd::LaunchPhase::started);
  CHECK(s.starts.size() == 1);
  // Confirmed once for this installation and version: not asked again.
  m.open("/w/spm", "config.yaml");
  REQUIRE(m.set_installation("ll-3.1.0"));
  s.installs[1].untested_confirmed = true;
  m.open("/w/spm", "config.yaml");
  REQUIRE(m.set_installation("ll-3.1.0"));
  CHECK(m.run() == sd::LaunchPhase::started);  // consent recorded too
}

TEST_CASE("an unusable installation cannot run", INSTALL_REQ) {
  FakeFlowRunService s;
  run_service(s);
  sd::DigitalFlowLaunchModel m(s);
  m.open("/w/spm", "config.yaml");
  REQUIRE(m.set_installation("broken"));
  CHECK_FALSE(m.can_run());
  CHECK(m.run() == sd::LaunchPhase::editing);
  CHECK(s.starts.empty());
}
