// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The first-launch "Privacy and updates" sheet and the network gate
// (openspec/changes/m13-operations task 15.1; board
// docs/design/mockups/Operations.dc.html pin 1; Q-TAPEOUT-126, -127): the
// defaults, the lines Use These Settings and close issue, and the scenario
// "No request before the first-launch sheet" run headless: the desktop's
// network operations go through the gate to a transport that fails the
// test on any call while the sheet is open.
//
// Owner: SHELL.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "ops_first_launch_model.hpp"

using namespace hefesto::shell::operations;

#define CONSENT_REQ "[cap:hefesto-product-operations][req:Operations settings and consent]"

namespace {

// A transport double: records each request, and fails the test when a
// request arrives while `forbidden` is set.
struct ScriptedTransport {
  bool forbidden = true;
  std::vector<std::string> requests;

  void request(const std::string& what) {
    if (forbidden) FAIL_CHECK("network request while the first-launch sheet is open: " << what);
    requests.push_back(what);
  }
};

// What the desktop does at startup: the daily update check, a pending
// crash report and the telemetry upload, each submitted to the gate.
void start_network_operations(NetworkGate& gate, ScriptedTransport& transport) {
  gate.submit(NetworkOperation::update_check, [&transport] { transport.request("update check"); });
  gate.submit(NetworkOperation::crash_report, [&transport] { transport.request("crash report"); });
  gate.submit(NetworkOperation::telemetry, [&transport] { transport.request("telemetry"); });
}

}  // namespace

TEST_CASE("First-launch sheet starts at the defaults ask, off, on", CONSENT_REQ) {
  const FirstLaunchModel model(false);
  REQUIRE(model.is_open());
  CHECK(model.choices() == kDefaultChoices);
  const FirstLaunchView view = model.view();
  CHECK(view.title == "Privacy and updates");
  CHECK(view.crash == 0);
  CHECK_FALSE(view.telemetry);
  CHECK(view.update_checks);
  CHECK(view.defaults_line == "Defaults: Ask · Off · On");
  CHECK(view.categories[0].title == "Crash reports");
  CHECK(view.categories[1].title == "Usage statistics");
  CHECK(view.categories[2].title == "Check for updates");
  CHECK(view.categories[0].sends.find("Never your designs") != std::string::npos);
  CHECK(view.categories[1].sends.find("No install id") != std::string::npos);
}

TEST_CASE("First-launch sheet is not shown once answered", CONSENT_REQ) {
  FirstLaunchModel model(true);
  CHECK_FALSE(model.is_open());
  CHECK(model.accept().empty());
  CHECK(model.close().empty());
}

TEST_CASE("Use These Settings writes the three choices and marks the sheet answered", CONSENT_REQ) {
  FirstLaunchModel model(false);
  model.set_crash(CrashChoice::never);
  model.set_telemetry(true);
  model.set_update_checks(false);
  CHECK(model.accept() == std::vector<std::string>{"preferences set privacy.crash-reports never",
                                                   "preferences set privacy.telemetry on",
                                                   "preferences set updates.check off", "preferences firstlaunch done"});
  CHECK_FALSE(model.is_open());
  CHECK(model.accept().empty());
}

TEST_CASE("Closing the sheet keeps the defaults", CONSENT_REQ) {
  FirstLaunchModel model(false);
  model.set_telemetry(true);  // changed, then closed without accepting
  CHECK(model.close() == std::vector<std::string>{"preferences firstlaunch done"});
  CHECK(model.choices() == kDefaultChoices);
  CHECK_FALSE(model.is_open());
}

TEST_CASE("No request before the first-launch sheet", CONSENT_REQ) {
  // A fresh installation: update checks are on by default.
  FirstLaunchModel sheet(false);
  NetworkGate gate(false, kDefaultChoices);
  ScriptedTransport transport;
  REQUIRE(sheet.is_open());
  start_network_operations(gate, transport);
  CHECK(transport.requests.empty());
  CHECK(gate.queued() == 3);
  CHECK_FALSE(gate.open());

  // Closed with the defaults: the update check runs; crash reports are
  // `ask` (sent only after the prompt) and telemetry is off.
  transport.forbidden = false;
  (void)sheet.close();
  gate.sheet_finished(sheet.choices());
  CHECK(transport.requests == std::vector<std::string>{"update check", "crash report"});
  CHECK(gate.queued() == 0);
}

TEST_CASE("Answers of the sheet decide which held operations run", CONSENT_REQ) {
  FirstLaunchModel sheet(false);
  NetworkGate gate(false, kDefaultChoices);
  ScriptedTransport transport;
  start_network_operations(gate, transport);
  transport.forbidden = false;
  sheet.set_crash(CrashChoice::never);
  sheet.set_update_checks(false);
  (void)sheet.accept();
  gate.sheet_finished(sheet.choices());
  CHECK(transport.requests.empty());

  // Later operations follow the answers at once.
  CHECK_FALSE(gate.submit(NetworkOperation::update_check, [&transport] { transport.request("update check"); }));
  gate.set_choices(ConsentChoices{CrashChoice::ask, true, true});
  CHECK(gate.submit(NetworkOperation::telemetry, [&transport] { transport.request("telemetry"); }));
  CHECK(transport.requests == std::vector<std::string>{"telemetry"});
}

TEST_CASE("An answered first launch opens the gate at startup", CONSENT_REQ) {
  NetworkGate gate(true, kDefaultChoices);
  ScriptedTransport transport;
  transport.forbidden = false;
  CHECK(gate.submit(NetworkOperation::update_check, [&transport] { transport.request("update check"); }));
  CHECK_FALSE(gate.submit(NetworkOperation::telemetry, [&transport] { transport.request("telemetry"); }));
  CHECK(transport.requests == std::vector<std::string>{"update check"});
}
