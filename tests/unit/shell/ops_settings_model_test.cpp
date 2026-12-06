// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Settings > Privacy & Updates, round-1 part (openspec/changes/m13-operations
// task 15.2; board docs/design/mockups/Operations.dc.html pins 2-4;
// Q-TAPEOUT-126, -130, -131, -134): the Privacy pane over resolved consent
// states (user, administrator-locked), the crash report list over
// `crashreport list` text, and the preview sheet showing the exact bytes.
//
// Owner: SHELL.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "ops_settings_model.hpp"

using namespace hefesto::shell::operations;

#define CONSENT_REQ "[cap:hefesto-product-operations][req:Operations settings and consent]"
#define STORAGE_REQ "[cap:hefesto-product-operations][req:Crash report storage and preview]"

TEST_CASE("Privacy pane shows the user's values and issues the setting lines", CONSENT_REQ) {
  PrivacyPaneModel pane(PrivacyState{});
  PrivacyPaneView view = pane.view();
  CHECK(view.crash == 0);
  CHECK_FALSE(view.crash_locked);
  CHECK(view.telemetry_label == "Off");
  CHECK(pane.choose_crash(CrashChoice::always) == "preferences set privacy.crash-reports always");
  CHECK_FALSE(pane.choose_crash(CrashChoice::always).has_value());  // unchanged
  CHECK(pane.set_telemetry(true) == "preferences set privacy.telemetry on");
  view = pane.view();
  CHECK(view.crash == 1);
  CHECK(view.telemetry);
  CHECK(view.telemetry_label == "On");
}

TEST_CASE("Administrator restricts telemetry", CONSENT_REQ) {
  // Site layer `off` over a user `on`: resolved off, from the administrator.
  PrivacyState state;
  state.choices.telemetry = false;
  state.telemetry_source = SettingSource::administrator;
  PrivacyPaneModel pane(state);
  const PrivacyPaneView view = pane.view();
  CHECK_FALSE(view.telemetry);
  CHECK(view.telemetry_locked);
  CHECK(view.telemetry_lock_text == "Turned off by your administrator");
  CHECK_FALSE(pane.set_telemetry(true).has_value());  // the switch issues nothing
  CHECK_FALSE(pane.view().telemetry);
}

TEST_CASE("Administrator-forced crash mode is locked", CONSENT_REQ) {
  PrivacyState state;
  state.choices.crash = CrashChoice::never;
  state.crash_source = SettingSource::administrator;
  PrivacyPaneModel pane(state);
  CHECK(pane.view().crash == 2);
  CHECK(pane.view().crash_lock_text == "Set by your administrator");
  CHECK_FALSE(pane.choose_crash(CrashChoice::ask).has_value());
}

TEST_CASE("Site layer cannot enable sending: an unset user value shows the default unlocked", CONSENT_REQ) {
  // The core resolves a site-layer `always` with no user value to `ask`
  // from the built-in default (scenario "Site layer cannot enable sending").
  PrivacyState state;
  state.choices.crash = CrashChoice::ask;
  state.crash_source = SettingSource::builtin;
  const PrivacyPaneView view = PrivacyPaneModel(state).view();
  CHECK(view.crash == 0);
  CHECK_FALSE(view.crash_locked);
}

TEST_CASE("Crash report list parses `crashreport list` and issues Show and Delete", STORAGE_REQ) {
  const std::string text =
      // Regression: the core prints `<id> <time> <process> <kind>`; the
      // kind was read as the process.
      "5f0c2a9e-7d41-4b8e-9a63-0e2f1c7b9d04 2026-12-06T14:03:00Z hefesto SIGSEGV\n"
      "\n"
      "a81d4410-0000-4000-8000-000000000001 2026-12-01T09:47:00Z hefesto-simd uncaught-exception\n"
      "bad line\n";
  CrashReportListModel list;
  list.set_rows(parse_crash_report_list(text));
  REQUIRE(list.rows().size() == 2);
  CHECK(list.rows()[0] == CrashReportRow{"5f0c2a9e-7d41-4b8e-9a63-0e2f1c7b9d04", "2026-12-06T14:03:00Z", "hefesto"});
  const CrashReportListView view = list.view();
  CHECK(view.rows[1].short_id == "a81d4410");
  CHECK(view.rows[1].process == "hefesto-simd");
  CHECK(view.count_text == "2 of at most 20 kept");
  CHECK(view.delete_all_enabled);
  CHECK(list.show(0) == "crashreport show 5f0c2a9e-7d41-4b8e-9a63-0e2f1c7b9d04");
  CHECK(list.remove(1) == "crashreport delete a81d4410-0000-4000-8000-000000000001");
  CHECK(list.remove_all() == "crashreport delete all");
  CHECK_FALSE(list.show(2).has_value());
  CHECK_FALSE(list.remove(7).has_value());
}

TEST_CASE("An empty crash report list offers no Delete All", STORAGE_REQ) {
  CrashReportListModel list;
  list.set_rows(parse_crash_report_list(""));
  CHECK(list.view().count_text == "No crash reports");
  CHECK_FALSE(list.view().delete_all_enabled);
  CHECK_FALSE(list.remove_all().has_value());
}

TEST_CASE("Preview sheet shows the exact bytes it received", STORAGE_REQ) {
  PreviewSheetModel sheet;
  CHECK(sheet.open(PreviewCategory::crash_report) == "preferences preview crash-report");
  CHECK(sheet.view().loading);
  // Bytes with a trailing newline, a tab, a non-ASCII character and an
  // embedded NUL stay as they are: no trimming, no reflow.
  std::string bytes = "{\n  \"format\": \"hefesto-crash/1\",\t\"gpu\": \"Apple M3 Pro — Metal\"\n}\n";
  bytes.push_back('\0');
  bytes += "tail";
  sheet.set_bytes(bytes);
  const PreviewSheetView view = sheet.view();
  CHECK_FALSE(view.loading);
  CHECK(view.bytes == bytes);
  CHECK(sheet.copy_text() == bytes);
  CHECK(view.size_text == "exact bytes · " + std::to_string(bytes.size()) + " B");
  CHECK(sheet.open(PreviewCategory::update_check) == "preferences preview update-check");
  CHECK(sheet.view().tab == 2);
  CHECK(sheet.view().bytes.empty());
  CHECK(sheet.open(PreviewCategory::telemetry) == "preferences preview telemetry");
  CHECK(sheet.open_report("5f0c2a9e") == "crashreport show 5f0c2a9e");
  CHECK(sheet.view().tab == 0);
}

TEST_CASE("Byte counts", STORAGE_REQ) {
  CHECK(byte_count_text(0) == "0 B");
  CHECK(byte_count_text(812) == "812 B");
  CHECK(byte_count_text(1536) == "1.5 KiB");
}
