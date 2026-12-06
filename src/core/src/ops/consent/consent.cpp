// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: CONSENT.

#include "hefesto/ops/consent/consent.hpp"

#include <algorithm>
#include <array>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include "hefesto/ops/consent/codes.hpp"
#include "hefesto/ops/consent/keys.hpp"

namespace hefesto::ops::consent {

namespace {

using app::SettingLayer;

/// How much a value restricts sending: 0 for the most permissive value.
int restrictiveness(std::string_view key, std::string_view value) {
  if (key == kCrashReports) {
    if (value == "never") {
      return 2;
    }
    return value == "ask" ? 1 : 0;
  }
  return value == "off" || value == "stable" ? 1 : 0;
}

/// The value a malformed site file forces.
std::string_view most_restrictive(std::string_view key) {
  if (key == kCrashReports) {
    return "never";
  }
  return key == kUpdateChannel ? "stable" : "off";
}

bool allowed_value(const KeyInfo& info, std::string_view value) {
  return std::find(info.values.begin(), info.values.end(), value) != info.values.end();
}

void warn_invalid(std::vector<diag::Diagnostic>* warnings, std::string_view key, std::string_view value,
                  std::string_view layer) {
  if (warnings != nullptr) {
    warnings->push_back(diag::make(codes::kInvalidValue, std::string{layer} + " value '" + std::string{value} +
                                                             "' of " + std::string{key} + " is not allowed"));
  }
}

struct Resolved {
  std::string value;
  Source source = Source::builtin_default;
};

Resolved resolve_key(const app::SettingsStack& settings, const SiteLayer& site, const KeyInfo& info,
                     std::vector<diag::Diagnostic>* warnings) {
  Resolved out{std::string{info.default_value}, Source::builtin_default};
  if (const auto user = settings.value_in(SettingLayer::user, info.name)) {
    if (allowed_value(info, *user)) {
      out = {*user, Source::user};
    } else {
      warn_invalid(warnings, info.name, *user, "user");
    }
  }
  if (site.malformed) {
    return {std::string{most_restrictive(info.name)}, Source::administrator};
  }
  const auto it = site.values.find(info.name);
  if (it == site.values.end()) {
    return out;
  }
  if (!allowed_value(info, it->second)) {
    warn_invalid(warnings, info.name, it->second, "site");
    return out;
  }
  const int site_rank = restrictiveness(info.name, it->second);
  if (site_rank > 0 && site_rank >= restrictiveness(info.name, out.value)) {
    out = {it->second, Source::administrator};
  }
  return out;
}

}  // namespace

std::string_view crash_mode_name(CrashMode mode) noexcept {
  switch (mode) {
    case CrashMode::always:
      return "always";
    case CrashMode::never:
      return "never";
    case CrashMode::ask:
      break;
  }
  return "ask";
}

std::string_view channel_name(Channel channel) noexcept {
  return channel == Channel::beta ? "beta" : "stable";
}

std::string_view source_name(Source source) noexcept {
  switch (source) {
    case Source::user:
      return "user";
    case Source::administrator:
      return "administrator";
    case Source::builtin_default:
      break;
  }
  return "default";
}

std::optional<CrashMode> parse_crash_mode(std::string_view text) noexcept {
  if (text == "ask") {
    return CrashMode::ask;
  }
  if (text == "always") {
    return CrashMode::always;
  }
  if (text == "never") {
    return CrashMode::never;
  }
  return std::nullopt;
}

std::optional<Channel> parse_channel(std::string_view text) noexcept {
  if (text == "stable") {
    return Channel::stable;
  }
  if (text == "beta") {
    return Channel::beta;
  }
  return std::nullopt;
}

SiteLayer read_site_layer(std::optional<std::string_view> text, std::vector<diag::Diagnostic>& warnings) {
  SiteLayer site;
  if (!text) {
    return site;
  }
  const auto malformed = [&](std::string why) {
    warnings.push_back(diag::make(codes::kSiteMalformed, "site settings ignored and sending restricted: " + why));
    site.values.clear();
    site.malformed = true;
    return site;
  };
  if (text->size() > kSiteFileLimit) {
    return malformed("larger than 64 KiB");
  }
  const auto json = nlohmann::json::parse(text->begin(), text->end(), nullptr, false);
  if (json.is_discarded() || !json.is_object()) {
    return malformed("not a JSON object");
  }
  for (const auto& [key, value] : json.items()) {
    if (!value.is_string()) {
      return malformed("the value of '" + key + "' is not a string");
    }
    site.values.emplace(key, value.get<std::string>());
  }
  return site;
}

platform::Path default_site_file() {
#if defined(__APPLE__)
  return platform::Path{"/Library/Application Support/Hefesto/site.json"};
#else
  return platform::Path{"/etc/hefesto/site.json"};
#endif
}

FirstLaunchState read_first_launch(std::optional<std::string_view> text, std::vector<diag::Diagnostic>& warnings) {
  if (!text) {
    return {};
  }
  const auto json = text->size() > kSiteFileLimit ? nlohmann::json(nlohmann::json::value_t::discarded)
                                                  : nlohmann::json::parse(text->begin(), text->end(), nullptr, false);
  // Member types are checked before reading: json.value() throws on a
  // wrong-typed member, and this runs outside the dispatcher at launch.
  const bool well_formed = !json.is_discarded() && json.is_object() && json.contains("answered") &&
                           json["answered"].is_boolean() && json.contains("version") &&
                           json["version"].is_number_integer() && json["version"] == 1;
  if (!well_formed) {
    warnings.push_back(diag::make(codes::kFirstLaunchMalformed, "first-launch state is malformed"));
    return {};
  }
  return FirstLaunchState{json["answered"].get<bool>(), false};
}

std::string first_launch_text() {
  return "{\"answered\":true,\"version\":1}\n";
}

bool Consent::network_allowed(Operation operation) const noexcept {
  if (!first_launch_answered) {
    return false;
  }
  switch (operation) {
    case Operation::crash_report:
      return crash != CrashMode::never;
    case Operation::telemetry:
      return telemetry;
    case Operation::update_check:
      return update_checks;
  }
  return false;
}

Consent resolve(const app::SettingsStack& settings, const SiteLayer& site, const FirstLaunchState& state,
                std::vector<diag::Diagnostic>* warnings) {
  Consent out;
  out.first_launch_answered = state.answered || state.headless;
  const auto crash = resolve_key(settings, site, *find_key(kCrashReports), warnings);
  const auto telemetry = resolve_key(settings, site, *find_key(kTelemetry), warnings);
  const auto check = resolve_key(settings, site, *find_key(kUpdateCheck), warnings);
  const auto channel = resolve_key(settings, site, *find_key(kUpdateChannel), warnings);
  out.crash = parse_crash_mode(crash.value).value_or(CrashMode::ask);
  out.telemetry = telemetry.value == "on";
  out.update_checks = check.value == "on";
  out.channel = parse_channel(channel.value).value_or(Channel::stable);
  out.sources = {crash.source, telemetry.source, check.source, channel.source};
  return out;
}

std::vector<diag::Diagnostic> ignored_layer_values(const app::SettingsStack& settings) {
  constexpr std::array kIgnoredLayers = {SettingLayer::pdk, SettingLayer::project, SettingLayer::session};
  std::vector<diag::Diagnostic> out;
  for (const auto& key : operations_keys()) {
    for (const auto layer : kIgnoredLayers) {
      if (settings.value_in(layer, key.name)) {
        out.push_back(diag::make_native(codes::kIgnoredLayer, std::string{key.name} + " set in the " +
                                                           std::string{app::layer_name(layer)} +
                                                           " layer is ignored; only the user preferences set it"));
      }
    }
  }
  return out;
}

}  // namespace hefesto::ops::consent
