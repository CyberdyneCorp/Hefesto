// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Consent in the user settings (run/consent.hpp).
//
// Owner: RUN.

#include "hefesto/digital/run/consent.hpp"

#include <algorithm>
#include <filesystem>
#include <set>
#include <system_error>

#include "digital/run/json_detail.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/install/install.hpp"

namespace hefesto::digital::run {

namespace {

using detail::Json;

Json consent_json(const app::SettingsStack& stack) {
  const auto text = stack.value_in(app::SettingLayer::user, install::kConsentSetting);  // never another layer
  if (!text || text->size() > RunLimits{}.settings_bytes) {
    return Json::object();
  }
  auto parsed = detail::parse_json(*text, 8, codes::kConsent, install::kConsentSetting);
  return parsed && parsed.value().is_object() ? std::move(parsed).value() : Json::object();
}

std::string quoted_word(const std::string& word) {
  const bool plain = !word.empty() && word.find_first_of(" \t\n'\"\\$`") == std::string::npos;
  return plain ? word : "'" + word + "'";
}

}  // namespace

std::string canonical_design(const platform::Path& design_dir) {
  std::error_code ec;
  const platform::Path absolute = std::filesystem::absolute(design_dir, ec);
  const platform::Path real = std::filesystem::weakly_canonical(ec ? design_dir : absolute, ec);
  return (ec ? absolute : real).lexically_normal().generic_string();
}

bool has_consent(const app::SettingsStack& stack, std::string_view version, const platform::Path& design_dir) {
  const Json json = consent_json(stack);
  const auto it = json.find(canonical_design(design_dir));
  if (it == json.end() || !it->is_array()) {
    return false;
  }
  return std::any_of(it->begin(), it->end(),
                     [&](const Json& v) { return v.is_string() && v.get<std::string>() == version; });
}

void record_consent(app::SettingsStack& stack, std::string_view version, const platform::Path& design_dir) {
  Json json = consent_json(stack);
  const std::string key = canonical_design(design_dir);
  std::set<std::string> versions;
  if (const auto it = json.find(key); it != json.end() && it->is_array()) {
    for (const Json& v : *it) {
      if (v.is_string()) {
        versions.insert(v.get<std::string>());
      }
    }
  }
  versions.insert(std::string{version});
  json[key] = Json(versions);
  stack.set(app::SettingLayer::user, install::kConsentSetting, detail::compact(json));
}

std::string consent_text(std::string_view executable, std::string_view version, const std::vector<std::string>& argv,
                         const platform::Path& design_dir) {
  std::string command;
  for (const std::string& word : argv) {
    command += (command.empty() ? "" : " ") + quoted_word(word);
  }
  return "Run the digital flow?\n"
         "Executable: " + std::string{executable} + " (LibreLane " + std::string{version} + ")\n"
         "Command: " + command + "\n"
         "Design directory: " + design_dir.string() + "\n"
         "The flow runs third-party programs and the design's own scripts with your permissions, and may access "
         "the network (nix and container modes may download software).";
}

}  // namespace hefesto::digital::run
