// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Opt-in, grant and start checks (agent-mcp-server "Disabled by default,
// per-project opt-in", "Tool classes and allowlist", "Confidential projects").

#include "hefesto/mcp/safety/optin.hpp"

#include <array>
#include <system_error>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "hefesto/app/settings_layers.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/pdk/manager.hpp"
#include "hefesto/settings/project_settings.hpp"

namespace hefesto::mcp::safety {

namespace {

using Json = nlohmann::ordered_json;
using tools::ToolClass;

constexpr std::array<std::pair<std::string_view, ToolClass>, 3> kClasses = {
    {{"read", ToolClass::read}, {"edit", ToolClass::edit}, {"run", ToolClass::run}}};

// Every layer that may narrow: all but the built-in defaults.
constexpr std::array<app::SettingLayer, 4> kNarrowingLayers = {app::SettingLayer::pdk, app::SettingLayer::user,
                                                               app::SettingLayer::project, app::SettingLayer::session};

std::optional<ToolClass> class_named(std::string_view name) {
  for (const auto& [text, cls] : kClasses) {
    if (text == name) {
      return cls;
    }
  }
  return std::nullopt;
}

bool on_in_any_layer(const app::SettingsStack& stack, std::string_view name) {
  for (const auto layer : kNarrowingLayers) {
    const auto value = stack.value_in(layer, name);
    if (value && settings::parse_bool(*value).value_or(false)) {
      return true;
    }
  }
  return false;
}

// Classes allowed by every layer that sets `mcp-allowed-classes`; nullopt
// when none sets it. A malformed value allows nothing.
std::optional<std::set<ToolClass>> project_allowed(const app::SettingsStack& stack) {
  std::optional<std::set<ToolClass>> allowed;
  for (const auto layer : kNarrowingLayers) {
    const auto value = stack.value_in(layer, app::kMcpAllowedClasses);
    if (!value) {
      continue;
    }
    const std::set<ToolClass> here = parse_class_list(*value).value_or(std::set<ToolClass>{});
    std::set<ToolClass> merged;
    for (const auto cls : here) {
      if (!allowed || allowed->contains(cls)) {
        merged.insert(cls);
      }
    }
    allowed = std::move(merged);
  }
  return allowed;
}

std::set<ToolClass> intersect(const std::set<ToolClass>& a, const std::optional<std::set<ToolClass>>& b) {
  if (!b) {
    return a;
  }
  std::set<ToolClass> out;
  for (const auto cls : a) {
    if (b->contains(cls)) {
      out.insert(cls);
    }
  }
  return out;
}

Json record_json(const OptIn& optin) {
  Json j = Json::object();
  j["enabled"] = optin.enabled;
  Json classes = Json::array();
  for (const auto& [text, cls] : kClasses) {
    if (optin.classes.contains(cls)) {
      classes.push_back(std::string{text});
    }
  }
  j["classes"] = std::move(classes);
  j["denied_tools"] = optin.denied_tools;
  j["approve_without_asking"] = optin.approve_without_asking;
  j["confidential_ack"] = optin.confidential_ack;
  return j;
}

bool read_classes(const Json& value, std::set<ToolClass>& out) {
  if (!value.is_array()) {
    return false;
  }
  out.clear();
  for (const auto& item : value) {
    const auto cls = item.is_string() ? class_named(item.get<std::string>()) : std::nullopt;
    if (!cls) {
      return false;
    }
    out.insert(*cls);
  }
  return true;
}

bool read_strings(const Json& value, std::set<std::string>& out) {
  if (!value.is_array()) {
    return false;
  }
  out.clear();
  for (const auto& item : value) {
    if (!item.is_string()) {
      return false;
    }
    out.insert(item.get<std::string>());
  }
  return true;
}

bool read_bool(const Json& record, const char* name, bool& out) {
  if (!record.contains(name)) {
    return true;
  }
  const Json& value = record[name];
  if (!value.is_boolean()) {
    return false;
  }
  out = value.get<bool>();
  return true;
}

// One record; nullopt when malformed.
std::optional<OptIn> parse_record(const Json& record) {
  if (!record.is_object()) {
    return std::nullopt;
  }
  OptIn optin;
  bool ok = read_bool(record, "enabled", optin.enabled) &&
            read_bool(record, "approve_without_asking", optin.approve_without_asking) &&
            read_bool(record, "confidential_ack", optin.confidential_ack);
  if (ok && record.contains("classes")) {
    ok = read_classes(record["classes"], optin.classes);
  }
  if (ok && record.contains("denied_tools")) {
    ok = read_strings(record["denied_tools"], optin.denied_tools);
  }
  return ok ? std::optional<OptIn>{std::move(optin)} : std::nullopt;
}

diag::Diagnostic malformed(std::string_view key, std::string_view why) {
  diag::Diagnostic d = diag::make(codes::kNotEnabled, "the MCP opt-in record of " + std::string{key} +
                                                                " is " + std::string{why} +
                                                                " and is treated as disabled");
  d.severity = diag::Severity::warning;
  return d;
}

std::string quoted_project(const platform::Path& project) {
  const std::string text = project.string();
  if (text.find_first_of(" \t'\"\\$`") == std::string::npos) {
    return text;
  }
  std::string out = "'";
  for (const char c : text) {
    out += c == '\'' ? std::string{"'\\''"} : std::string(1, c);
  }
  return out + "'";
}

}  // namespace

std::string optin_key(const platform::Path& project) {
  std::error_code ec;
  const platform::Path canonical = std::filesystem::canonical(project, ec);
  if (!ec) {
    return canonical.generic_string();
  }
  const platform::Path absolute = std::filesystem::absolute(project, ec);
  return (ec ? project : absolute).lexically_normal().generic_string();
}

std::optional<std::set<ToolClass>> parse_class_list(std::string_view text) {
  std::set<ToolClass> out;
  while (true) {
    const auto comma = text.find(',');
    const auto cls = class_named(text.substr(0, comma));
    if (!cls) {
      return std::nullopt;
    }
    out.insert(*cls);
    if (comma == std::string_view::npos) {
      return out;
    }
    text.remove_prefix(comma + 1);
  }
}

std::string class_list(const std::set<ToolClass>& classes) {
  std::string out;
  for (const auto& [text, cls] : kClasses) {
    if (classes.contains(cls)) {
      out += (out.empty() ? "" : ",") + std::string{text};
    }
  }
  return out;
}

std::string optin_to_json(const OptIn& optin) {
  return record_json(optin).dump();
}

LoadedOptIn load_optin(const app::SettingsStack& stack, const platform::Path& project_canonical) {
  LoadedOptIn loaded;
  const auto text = stack.value_in(app::SettingLayer::user, app::kMcpOptins);  // never another layer
  if (!text || text->empty()) {
    return loaded;
  }
  const std::string key = project_canonical.generic_string();
  const Json map = Json::parse(*text, nullptr, /*allow_exceptions=*/false);
  if (map.is_discarded() || !map.is_object()) {
    loaded.warning = malformed(key, "in a malformed mcp-optins setting");
    return loaded;
  }
  const auto it = map.find(key);
  if (it == map.end()) {
    return loaded;
  }
  if (it->dump().size() > kMaxOptInRecord) {
    loaded.warning = malformed(key, "larger than 64 KiB");
    return loaded;
  }
  if (auto record = parse_record(*it)) {
    loaded.optin = std::move(*record);
  } else {
    loaded.warning = malformed(key, "malformed");
  }
  return loaded;
}

std::string with_optin(std::string_view optins, std::string_view key, const std::optional<OptIn>& optin) {
  Json map = optins.empty() ? Json::object() : Json::parse(optins, nullptr, /*allow_exceptions=*/false);
  if (map.is_discarded() || !map.is_object()) {
    map = Json::object();
  }
  if (optin) {
    map[std::string{key}] = record_json(*optin);
  } else {
    map.erase(std::string{key});
  }
  return map.dump();
}

diag::Status save_optin(platform::FileSystem& fs, const platform::Path& preferences,
                        const platform::Path& project_canonical, const std::optional<OptIn>& optin) {
  app::SettingsStack stack;
  if (auto loaded = app::load_preferences(fs, preferences, stack); !loaded) {
    return loaded;
  }
  const std::string current = stack.value_in(app::SettingLayer::user, app::kMcpOptins).value_or("");
  const std::string updated = with_optin(current, project_canonical.generic_string(), optin);
  if (updated == "{}") {
    stack.clear(app::SettingLayer::user, app::kMcpOptins);
  } else {
    stack.set(app::SettingLayer::user, app::kMcpOptins, updated);
  }
  if (auto made = fs.create_directories(preferences.parent_path()); !made) {
    return made;
  }
  return app::save_preferences(fs, preferences, stack);
}

PdkMark pdk_confidential_mark(const app::SettingsStack& stack, const std::vector<std::string>& pdk_names) {
  PdkMark out;
  if (pdk_names.empty()) {
    return out;
  }
  // Never another layer: a project or PDK cannot clear the user's mark.
  const auto text = stack.value_in(app::SettingLayer::user, pdk::kConfidentialMarks);
  const pdk::ConfidentialMarks marks = pdk::parse_confidential_marks(text.value_or(""));
  out.marked = pdk::marked_confidential(marks, pdk_names);
  out.warning = marks.warning;
  return out;
}

bool is_confidential(const app::SettingsStack& stack, std::optional<bool> pdk_mark) {
  return pdk_mark.value_or(false) || on_in_any_layer(stack, app::kConfidential);
}

tools::Grant compute_grant(const OptIn& optin, const app::SettingsStack& stack,
                           const std::optional<std::set<ToolClass>>& allow_flag) {
  tools::Grant grant;
  grant.classes.clear();  // a Grant starts with read: nothing is granted until enabled
  if (!optin.enabled) {
    return grant;
  }
  grant.classes = intersect(intersect(optin.classes, project_allowed(stack)), allow_flag);
  grant.denied_tools = {optin.denied_tools.begin(), optin.denied_tools.end()};
  return grant;
}

diag::Status check_start(const OptIn& optin, const app::SettingsStack& stack, bool confidential,
                         const platform::Path& project) {
  const std::string where = quoted_project(project);
  if (!optin.enabled) {
    return diag::make(codes::kNotEnabled, "the MCP server is not enabled for " + project.string() +
                                                    "; run: hefesto-cli mcp enable --project " + where);
  }
  const auto allowed = project_allowed(stack);
  if (on_in_any_layer(stack, app::kMcpDisabled) || (allowed && intersect(optin.classes, allowed).empty())) {
    return diag::make(codes::kProjectRestricted,
                      "the project's settings disable the MCP server (mcp-disabled or mcp-allowed-classes); "
                      "change them in " + where + "/hefesto.project");
  }
  if (confidential && !optin.confidential_ack) {
    return diag::make(codes::kConfidential,
                      "the project is confidential and its layout and PDK data would become readable by the "
                      "MCP client; run: hefesto-cli mcp enable --project " + where + " --acknowledge-confidential");
  }
  return diag::Done{};
}

}  // namespace hefesto::mcp::safety
