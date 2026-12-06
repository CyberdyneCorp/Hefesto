// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: PERM (openspec/changes/m13-plugins design D13, Q-PLUGIN-19).

#include "hefesto/plugin/perm/state_store.hpp"

#include <algorithm>
#include <utility>

#include <nlohmann/json.hpp>

#include "hefesto/plugin/perm/codes.hpp"

namespace hefesto::plugin::perm {

namespace {

using Json = nlohmann::json;

constexpr std::string_view kKinds[] = {"native", "script", "builtin"};

hefesto::diag::Diagnostic state_error(const std::string& why) {
  return hefesto::diag::make(codes::kSecStateFile, "plugin state file state.json: " + why);
}

/// Tracks array/object nesting over JSON text, skipping strings.
struct NestingScanner {
  std::size_t depth = 0;
  std::size_t deepest = 0;
  bool in_string = false;
  bool escaped = false;

  void string_char(char c) {
    if (escaped) {
      escaped = false;
    } else if (c == '\\') {
      escaped = true;
    } else {
      in_string = c != '"';
    }
  }
  void code_char(char c) {
    if (c == '"') {
      in_string = true;
    } else if (c == '[' || c == '{') {
      deepest = std::max(deepest, ++depth);
    } else if ((c == ']' || c == '}') && depth > 0) {
      --depth;
    }
  }
};

/// The deepest array/object nesting in `bytes` (strings skipped), stopping
/// as soon as it passes `limit`.
std::size_t nesting_depth(std::string_view bytes, std::size_t limit) {
  NestingScanner scanner;
  for (const char c : bytes) {
    if (scanner.in_string) {
      scanner.string_char(c);
    } else {
      scanner.code_char(c);
    }
    if (scanner.deepest > limit) {
      break;
    }
  }
  return scanner.deepest;
}

bool known_kind(std::string_view kind) {
  return std::find(std::begin(kKinds), std::end(kKinds), kind) != std::end(kKinds);
}

/// The string member `key` of `object` when present; `fallback` when
/// absent; nullopt when present but not a string.
std::optional<std::string> string_member(const Json& object, const char* key, std::string fallback) {
  const auto it = object.find(key);
  if (it == object.end()) {
    return fallback;
  }
  if (!it->is_string()) {
    return std::nullopt;
  }
  return it->get<std::string>();
}

hefesto::diag::Outcome<std::vector<std::string>> read_permissions(const Json& grant) {
  const auto it = grant.find("permissions");
  if (it == grant.end() || !it->is_array()) {
    return state_error("a grant needs a permissions array");
  }
  std::vector<std::string> out;
  for (const auto& item : *it) {
    if (!item.is_string()) {
      return state_error("a granted permission is not a string");
    }
    auto permission = Permission::parse(item.get<std::string>());
    if (!permission) {
      return state_error(permission.error().text);
    }
    out.push_back(permission.value().text());
  }
  std::sort(out.begin(), out.end());
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}

hefesto::diag::Outcome<Grant> read_grant(const Json& grant) {
  if (!grant.is_object()) {
    return state_error("a grant is not an object");
  }
  auto permissions = read_permissions(grant);
  if (!permissions) {
    return permissions.error();
  }
  const auto key_id = string_member(grant, "keyId", std::string{kUnsignedKey});
  const auto kind = string_member(grant, "kind", "native");
  const auto date = string_member(grant, "date", "");
  if (!key_id || key_id->empty() || !kind || !known_kind(*kind) || !date) {
    return state_error("a grant has a malformed keyId, kind or date");
  }
  return Grant{std::move(permissions).value(), *key_id, *kind, *date};
}

hefesto::diag::Outcome<PluginState> read_plugin(const Json& entry) {
  if (!entry.is_object()) {
    return state_error("a plugin entry is not an object");
  }
  PluginState state;
  if (const auto it = entry.find("enabled"); it != entry.end()) {
    if (!it->is_boolean()) {
      return state_error("enabled is not a boolean");
    }
    state.enabled = it->get<bool>();
  }
  if (const auto it = entry.find("pinnedVersion"); it != entry.end()) {
    if (!it->is_string()) {
      return state_error("pinnedVersion is not a string");
    }
    state.pinned_version = it->get<std::string>();
  }
  if (const auto it = entry.find("grant"); it != entry.end()) {
    auto grant = read_grant(*it);
    if (!grant) {
      return grant.error();
    }
    state.grant = std::move(grant).value();
  }
  return state;
}

hefesto::diag::Status check_root(const Json& root) {
  if (!root.is_object()) {
    return state_error("the top level is not an object");
  }
  const auto schema = root.find("schema");
  if (schema == root.end() || !schema->is_number_integer() || schema->get<std::int64_t>() != kStateSchema) {
    return state_error("schema must be 1");
  }
  const auto plugins = root.find("plugins");
  if (plugins != root.end() && !plugins->is_object()) {
    return state_error("plugins is not an object");
  }
  return hefesto::diag::Done{};
}

Json grant_json(const Grant& grant) {
  Json out = Json::object();
  out["date"] = grant.date;
  out["keyId"] = grant.key_id;
  out["kind"] = grant.kind;
  out["permissions"] = grant.permissions;
  return out;
}

}  // namespace

bool Grant::covers(const PermissionSet& requested, std::string_view key_id_now, std::string_view kind_now) const {
  if (key_id != key_id_now || kind != kind_now) {
    return false;
  }
  const auto wanted = requested.sorted_texts();
  return std::includes(permissions.begin(), permissions.end(), wanted.begin(), wanted.end());
}

std::string_view consent_reason_name(ConsentReason reason) noexcept {
  switch (reason) {
    case ConsentReason::none:
      return "none";
    case ConsentReason::first_time:
      return "first-time";
    case ConsentReason::permissions_added:
      return "permissions-added";
    case ConsentReason::key_changed:
      return "key-changed";
    case ConsentReason::kind_changed:
      return "kind-changed";
  }
  return "none";
}

ConsentReason consent_needed(const std::optional<Grant>& grant, const PermissionSet& requested,
                             std::string_view key_id, std::string_view kind) {
  if (!grant) {
    return ConsentReason::first_time;
  }
  if (grant->key_id != key_id) {
    return ConsentReason::key_changed;
  }
  if (grant->kind != kind) {
    return ConsentReason::kind_changed;
  }
  return grant->covers(requested, key_id, kind) ? ConsentReason::none : ConsentReason::permissions_added;
}

Grant make_grant(const PermissionSet& requested, std::string_view key_id, std::string_view kind,
                 std::string_view date) {
  return Grant{requested.sorted_texts(), std::string{key_id}, std::string{kind}, std::string{date}};
}

hefesto::diag::Outcome<State> parse_state(std::string_view bytes) {
  if (bytes.size() > kMaxStateBytes) {
    return state_error(std::to_string(bytes.size()) + " bytes is more than the limit of " +
                       std::to_string(kMaxStateBytes));
  }
  if (nesting_depth(bytes, kMaxStateNesting) > kMaxStateNesting) {
    return state_error("JSON nesting deeper than 32");
  }
  const Json root = Json::parse(bytes.begin(), bytes.end(), nullptr, /*allow_exceptions=*/false);
  if (root.is_discarded()) {
    return state_error("not valid JSON");
  }
  if (auto ok = check_root(root); !ok) {
    return ok.error();
  }
  State state;
  const auto plugins = root.find("plugins");
  if (plugins == root.end()) {
    return state;
  }
  for (const auto& [id, entry] : plugins->items()) {
    auto plugin = read_plugin(entry);
    if (!plugin) {
      return plugin.error();
    }
    state.plugins.emplace(id, std::move(plugin).value());
  }
  return state;
}

std::string serialize_state(const State& state) {
  Json plugins = Json::object();
  for (const auto& [id, plugin] : state.plugins) {
    Json entry = Json::object();
    entry["enabled"] = plugin.enabled;
    if (plugin.pinned_version) {
      entry["pinnedVersion"] = *plugin.pinned_version;
    }
    if (plugin.grant) {
      entry["grant"] = grant_json(*plugin.grant);
    }
    plugins[id] = std::move(entry);
  }
  Json root = Json::object();
  root["plugins"] = std::move(plugins);
  root["schema"] = kStateSchema;
  return root.dump(-1, ' ', false, Json::error_handler_t::replace) + "\n";
}

StateStore::StateStore(platform::FileSystem& fs, platform::Path app_data)
    : fs_(fs), path_(std::move(app_data) / "plugins" / "state.json") {}

hefesto::diag::Outcome<State> StateStore::load() {
  if (!fs_.exists(path_)) {
    return State{};
  }
  auto bytes = fs_.read_at_most(path_, kMaxStateBytes + 1);
  if (!bytes) {
    return state_error(bytes.error().text);
  }
  return parse_state(bytes.value());
}

hefesto::diag::Status StateStore::save(const State& state) {
  const std::string text = serialize_state(state);
  if (text.size() > kMaxStateBytes) {
    return state_error(std::to_string(text.size()) + " bytes is more than the limit of " +
                       std::to_string(kMaxStateBytes) + "; nothing was written");
  }
  if (auto made = fs_.create_directories(path_.parent_path()); !made) {
    return state_error(made.error().text);
  }
  if (auto written = fs_.write_atomic(path_, text); !written) {
    return state_error(written.error().text);
  }
  return hefesto::diag::Done{};
}

}  // namespace hefesto::plugin::perm
