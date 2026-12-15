// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Installations and untested-version confirmations in the user layer of the
// settings stack (install/install.hpp; Q-DIGITAL-22: user settings only,
// never a project or design directory).
//
// Owner: RUN.

#include <algorithm>
#include <set>

#include "digital/run/json_detail.hpp"
#include "hefesto/app/settings_layers.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/install/install.hpp"

namespace hefesto::digital::install {

namespace {

using run::detail::Json;

constexpr std::string_view kFlowPrefix = "flow-";

diag::Diagnostic malformed(std::string_view what) {
  return diag::make(codes::kInstallUnusable,
                    "The user setting " + std::string{kInstallationsSetting} + " is malformed: " + std::string{what});
}

std::optional<Json> user_json(const app::SettingsStack& stack, std::string_view name, std::uint64_t max_bytes) {
  const auto text = stack.value_in(app::SettingLayer::user, name);  // never another layer
  if (!text || text->size() > max_bytes) {
    return std::nullopt;
  }
  auto parsed = run::detail::parse_json(*text, 8, codes::kInstallUnusable, name);
  return parsed ? std::optional<Json>{std::move(parsed).value()} : std::nullopt;
}

diag::Outcome<Installation> installation_from(const Json& item) {
  if (!item.is_object()) {
    return malformed("an entry is not an object");
  }
  Installation inst;
  inst.name = run::detail::string_member(item, "name");
  inst.target = run::detail::string_member(item, "target");
  inst.pdk_hashes = run::detail::string_member(item, "pdk_hashes");
  inst.version = run::detail::string_member(item, "version");
  const auto mode = parse_mode(run::detail::string_member(item, "mode"));
  if (inst.name.empty() || inst.target.empty() || !mode) {
    return malformed("an entry lacks a name, a target or a known mode");
  }
  inst.mode = *mode;
  const auto overrides = item.find("overrides");
  if (overrides != item.end() && overrides->is_array()) {
    for (const Json& pair : *overrides) {
      if (pair.is_array() && pair.size() == 2 && pair[0].is_string() && pair[1].is_string()) {
        inst.overrides.emplace_back(pair[0].get<std::string>(), pair[1].get<std::string>());
      }
    }
  }
  return inst;
}

Json installation_to(const Installation& inst) {
  Json overrides = Json::array();
  for (const auto& [name, value] : inst.overrides) {
    overrides.push_back(Json::array({name, value}));
  }
  return Json{{"mode", std::string{mode_name(inst.mode)}}, {"name", inst.name},      {"overrides", overrides},
              {"pdk_hashes", inst.pdk_hashes},           {"target", inst.target}, {"version", inst.version}};
}

}  // namespace

diag::Outcome<std::vector<Installation>> read_installations(const app::SettingsStack& stack,
                                                            const run::RunLimits& limits) {
  const auto text = stack.value_in(app::SettingLayer::user, kInstallationsSetting);
  if (!text || text->empty()) {
    return std::vector<Installation>{};
  }
  if (text->size() > limits.settings_bytes) {
    return run::detail::limit_reached(kInstallationsSetting, "bytes", limits.settings_bytes);
  }
  auto parsed = run::detail::parse_json(*text, 8, codes::kInstallUnusable, kInstallationsSetting);
  if (!parsed) {
    return parsed.error();
  }
  if (!parsed.value().is_array()) {
    return malformed("not a JSON array");
  }
  if (parsed.value().size() > limits.installations) {
    return run::detail::limit_reached(kInstallationsSetting, "installations", limits.installations);
  }
  std::vector<Installation> out;
  for (const Json& item : parsed.value()) {
    auto inst = installation_from(item);
    if (!inst) {
      return inst.error();
    }
    out.push_back(std::move(inst).value());
  }
  return out;
}

std::string installations_json(const std::vector<Installation>& installations) {
  Json array = Json::array();
  for (const Installation& inst : installations) {
    array.push_back(installation_to(inst));
  }
  return run::detail::compact(array);
}

void write_installations(app::SettingsStack& stack, const std::vector<Installation>& installations) {
  if (installations.empty()) {
    stack.clear(app::SettingLayer::user, kInstallationsSetting);
    return;
  }
  stack.set(app::SettingLayer::user, kInstallationsSetting, installations_json(installations));
}

const Installation* find_installation(const std::vector<Installation>& installations, std::string_view name) noexcept {
  const auto it = std::find_if(installations.begin(), installations.end(),
                               [&](const Installation& i) { return i.name == name; });
  return it == installations.end() ? nullptr : &*it;
}

bool untested_confirmed(const app::SettingsStack& stack, std::string_view name, std::string_view version) {
  const auto json = user_json(stack, kUntestedSetting, run::RunLimits{}.settings_bytes);
  if (!json || !json->is_object()) {
    return false;
  }
  const auto it = json->find(name);
  if (it == json->end() || !it->is_array()) {
    return false;
  }
  return std::any_of(it->begin(), it->end(), [&](const Json& v) { return v.is_string() && v.get<std::string>() == version; });
}

void confirm_untested(app::SettingsStack& stack, std::string_view name, std::string_view version) {
  Json json = user_json(stack, kUntestedSetting, run::RunLimits{}.settings_bytes).value_or(Json::object());
  if (!json.is_object()) {
    json = Json::object();
  }
  std::set<std::string> versions;
  if (const auto it = json.find(name); it != json.end() && it->is_array()) {
    for (const Json& v : *it) {
      if (v.is_string()) {
        versions.insert(v.get<std::string>());
      }
    }
  }
  versions.insert(std::string{version});
  json[std::string{name}] = Json(versions);
  stack.set(app::SettingLayer::user, kUntestedSetting, run::detail::compact(json));
}

diag::Status persist_user_settings(platform::FileSystem& fs, const platform::Path& preferences,
                                   const app::SettingsStack& stack) {
  app::SettingsStack merged;
  if (fs.exists(preferences)) {
    if (auto loaded = app::load_preferences(fs, preferences, merged); !loaded) {
      return loaded.error();
    }
  }
  std::set<std::string> names{std::string{kInstallationsSetting}, std::string{kUntestedSetting},
                              std::string{kConsentSetting}};
  for (const std::string& name : stack.names()) {
    if (name.starts_with(kFlowPrefix)) {
      names.insert(name);
    }
  }
  for (const std::string& name : names) {
    const auto value = stack.value_in(app::SettingLayer::user, name);
    if (value) {
      merged.set(app::SettingLayer::user, name, *value);
    } else {
      merged.clear(app::SettingLayer::user, name);
    }
  }
  if (auto made = fs.create_directories(preferences.parent_path()); !made) {
    return made.error();
  }
  return app::save_preferences(fs, preferences, merged);
}

}  // namespace hefesto::digital::install
