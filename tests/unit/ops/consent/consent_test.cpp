// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Consent resolution and the first-launch state (capability
// hefesto-product-operations "Operations settings and consent";
// openspec/changes/m13-operations tasks.md 2.4, 4.1; Q-TAPEOUT-126, -127).
// The settings are native (no Magic counterpart): the same results with
// magic-compat ON and OFF.
//
// Owner: CONSENT.

#include <catch2/catch_test_macros.hpp>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/app/project_file.hpp"
#include "hefesto/app/settings_layers.hpp"
#include "hefesto/app/settings_stack.hpp"
#include "hefesto/ops/consent/codes.hpp"
#include "hefesto/ops/consent/consent.hpp"
#include "hefesto/ops/consent/keys.hpp"

namespace app = hefesto::app;
namespace consent = hefesto::ops::consent;
namespace diag = hefesto::diag;

#define CONSENT_TAGS "[cap:hefesto-product-operations][req:Operations settings and consent]"

namespace {

consent::Consent resolve(const app::SettingsStack& stack, const consent::SiteLayer& site = {},
                         consent::FirstLaunchState state = {true, false}) {
  return consent::resolve(stack, site, state);
}

consent::SiteLayer site_of(std::string_view json) {
  std::vector<diag::Diagnostic> warnings;
  return consent::read_site_layer(json, warnings);
}

}  // namespace

TEST_CASE("the operations settings have the defaults of Q-TAPEOUT-126", CONSENT_TAGS) {
  app::SettingsStack stack;
  app::install_builtin_defaults(stack);
  const auto c = resolve(stack);
  CHECK(c.crash == consent::CrashMode::ask);
  CHECK_FALSE(c.telemetry);
  CHECK(c.update_checks);
  CHECK(c.channel == consent::Channel::stable);
  CHECK(c.source_of(consent::Key::crash_reports) == consent::Source::builtin_default);
  CHECK(consent::operations_keys().size() == 7);
  REQUIRE(consent::find_key("privacy.crash-reports") != nullptr);
  CHECK(consent::find_key("privacy.crash-reports")->default_value == "ask");
  CHECK(consent::find_key("units") == nullptr);
}

TEST_CASE("user values set the operations settings", CONSENT_TAGS) {
  app::SettingsStack stack;
  stack.set(app::SettingLayer::user, consent::kCrashReports, "always");
  stack.set(app::SettingLayer::user, consent::kTelemetry, "on");
  stack.set(app::SettingLayer::user, consent::kUpdateCheck, "off");
  stack.set(app::SettingLayer::user, consent::kUpdateChannel, "beta");
  const auto c = resolve(stack);
  CHECK(c.crash == consent::CrashMode::always);
  CHECK(c.telemetry);
  CHECK_FALSE(c.update_checks);
  CHECK(c.channel == consent::Channel::beta);
  CHECK(c.source_of(consent::Key::telemetry) == consent::Source::user);
}

TEST_CASE("an invalid user value keeps the default with OPS-CONSENT-002", CONSENT_TAGS) {
  app::SettingsStack stack;
  stack.set(app::SettingLayer::user, consent::kTelemetry, "yes");
  std::vector<diag::Diagnostic> warnings;
  const auto c = consent::resolve(stack, {}, {true, false}, &warnings);
  CHECK_FALSE(c.telemetry);
  REQUIRE(warnings.size() == 1);
  CHECK(warnings.front().code == consent::codes::kInvalidValue);
}

TEST_CASE("Administrator restricts telemetry", CONSENT_TAGS) {
  // GIVEN the site layer sets privacy.telemetry to off and the user layer sets it to on
  app::SettingsStack stack;
  stack.set(app::SettingLayer::user, consent::kTelemetry, "on");
  const auto site = site_of(R"({"privacy.telemetry":"off"})");
  // WHEN the setting is resolved
  const auto c = resolve(stack, site);
  // THEN telemetry is off, and Settings shows that an administrator disabled it
  CHECK_FALSE(c.telemetry);
  CHECK(c.source_of(consent::Key::telemetry) == consent::Source::administrator);
  CHECK(consent::source_name(c.source_of(consent::Key::telemetry)) == "administrator");
}

TEST_CASE("Site layer cannot enable sending", CONSENT_TAGS) {
  // GIVEN the site layer sets privacy.crash-reports to always and the user layer does not set it
  app::SettingsStack stack;
  const auto site = site_of(R"({"privacy.crash-reports":"always","privacy.telemetry":"on","updates.channel":"beta"})");
  // WHEN the setting is resolved
  const auto c = resolve(stack, site);
  // THEN it is ask
  CHECK(c.crash == consent::CrashMode::ask);
  CHECK(c.source_of(consent::Key::crash_reports) == consent::Source::builtin_default);
  CHECK_FALSE(c.telemetry);
  CHECK(c.channel == consent::Channel::stable);
}

TEST_CASE("the site layer restricts in order never < ask < always", CONSENT_TAGS) {
  app::SettingsStack stack;
  stack.set(app::SettingLayer::user, consent::kCrashReports, "always");
  CHECK(resolve(stack, site_of(R"({"privacy.crash-reports":"ask"})")).crash == consent::CrashMode::ask);
  CHECK(resolve(stack, site_of(R"({"privacy.crash-reports":"never"})")).crash == consent::CrashMode::never);
  stack.set(app::SettingLayer::user, consent::kCrashReports, "never");
  CHECK(resolve(stack, site_of(R"({"privacy.crash-reports":"ask"})")).crash == consent::CrashMode::never);
  stack.set(app::SettingLayer::user, consent::kUpdateChannel, "beta");
  CHECK(resolve(stack, site_of(R"({"updates.channel":"stable"})")).channel == consent::Channel::stable);
  stack.set(app::SettingLayer::user, consent::kUpdateCheck, "on");
  CHECK_FALSE(resolve(stack, site_of(R"({"updates.check":"off"})")).update_checks);
}

TEST_CASE("a malformed site file restricts every operations setting", CONSENT_TAGS) {
  app::SettingsStack stack;
  stack.set(app::SettingLayer::user, consent::kTelemetry, "on");
  stack.set(app::SettingLayer::user, consent::kCrashReports, "always");
  for (const std::string& bad : {std::string{"[1]"}, std::string{"{\"privacy.telemetry\":1}"}, std::string{"{"},
                                std::string(consent::kSiteFileLimit + 1, ' ')}) {
    std::vector<diag::Diagnostic> warnings;
    const auto site = consent::read_site_layer(bad, warnings);
    CHECK(site.malformed);
    REQUIRE(warnings.size() == 1);
    CHECK(warnings.front().code == consent::codes::kSiteMalformed);
    const auto c = resolve(stack, site);
    CHECK(c.crash == consent::CrashMode::never);
    CHECK_FALSE(c.telemetry);
    CHECK_FALSE(c.update_checks);
  }
  std::vector<diag::Diagnostic> none;
  CHECK_FALSE(consent::read_site_layer(std::nullopt, none).malformed);
  CHECK(none.empty());
}

TEST_CASE("No request before the first-launch sheet", CONSENT_TAGS) {
  // GIVEN a fresh desktop installation with update checks on by default
  app::SettingsStack stack;
  std::vector<diag::Diagnostic> warnings;
  const auto fresh = consent::read_first_launch(std::nullopt, warnings);
  CHECK_FALSE(fresh.answered);
  // WHEN the app starts and the Privacy and updates sheet is still open
  auto c = consent::resolve(stack, {}, fresh);
  CHECK(c.update_checks);
  // THEN no update check, crash report or telemetry request is allowed
  CHECK_FALSE(c.network_allowed(consent::Operation::update_check));
  CHECK_FALSE(c.network_allowed(consent::Operation::crash_report));
  CHECK_FALSE(c.network_allowed(consent::Operation::telemetry));
  // Once the sheet is answered or closed (defaults kept), the settings decide.
  const auto answered = consent::read_first_launch(consent::first_launch_text(), warnings);
  CHECK(warnings.empty());
  c = consent::resolve(stack, {}, answered);
  CHECK(c.network_allowed(consent::Operation::update_check));
  CHECK(c.network_allowed(consent::Operation::crash_report));
  CHECK_FALSE(c.network_allowed(consent::Operation::telemetry));
}

TEST_CASE("the headless CLI never shows the sheet and follows the settings", CONSENT_TAGS) {
  app::SettingsStack stack;
  stack.set(app::SettingLayer::user, consent::kCrashReports, "never");
  const auto c = consent::resolve(stack, {}, consent::FirstLaunchState{false, true});
  CHECK(c.first_launch_answered);
  CHECK_FALSE(c.network_allowed(consent::Operation::crash_report));
  CHECK(c.network_allowed(consent::Operation::update_check));
}

TEST_CASE("a malformed first-launch file counts as not answered", CONSENT_TAGS) {
  for (const std::string_view bad : {"", "{}", "{\"answered\":\"yes\",\"version\":1}", "{\"answered\":true}",
                                     "{\"answered\":true,\"version\":2}",
                                     // Regression (review of PR #189, finding 2): a wrong-typed member threw
                                     // nlohmann::type_error out of the desktop's constructor.
                                     "{\"answered\":true,\"version\":\"1\"}", "{\"answered\":true,\"version\":null}",
                                     "{\"answered\":true,\"version\":1.5}"}) {
    INFO(bad);
    std::vector<diag::Diagnostic> warnings;
    CHECK_FALSE(consent::read_first_launch(bad, warnings).answered);
    REQUIRE(warnings.size() == 1);
    CHECK(warnings.front().code == consent::codes::kFirstLaunchMalformed);
  }
}

TEST_CASE("a project file setting privacy.telemetry is ignored with a warning", CONSENT_TAGS) {
  app::SettingsStack stack;
  app::install_builtin_defaults(stack);
  app::ProjectFile project;
  project.extra_settings["privacy.telemetry"] = "on";
  project.extra_settings["updates.feed-url"] = "https://example.com/feed";
  app::apply_project(stack, project);
  stack.set(app::SettingLayer::session, consent::kCrashReports, "always");
  const auto c = resolve(stack);
  CHECK_FALSE(c.telemetry);
  CHECK(c.crash == consent::CrashMode::ask);
  const auto ignored = consent::ignored_layer_values(stack);
  REQUIRE(ignored.size() == 3);
  for (const auto& d : ignored) {
    CHECK(d.code == consent::codes::kIgnoredLayer);
    CHECK(d.severity == diag::Severity::warning);
    CHECK(d.native_only);  // Magic never prints it: the magic console drops it
  }
  CHECK(ignored[0].text.find("privacy.crash-reports set in the session layer") == 0);
}

TEST_CASE("preference sync never carries the operations settings", CONSENT_TAGS) {
  for (const auto& key : consent::operations_keys()) {
    CHECK(consent::excluded_from_sync(key.name));
  }
  CHECK_FALSE(consent::excluded_from_sync("units"));
  CHECK_FALSE(consent::excluded_from_sync("magic-compat"));
}
