// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Script plugins in a test session: the bridge's PluginSession (every
// command, an in-memory file system, a small technology, a dispatcher on
// this thread) plus bridge::Services over it, and script plugins installed
// under /plugins/<id>/1.0.0/ (plugin.json and main.tcl) and loaded through
// script::make_instance, the factory seam registry::Services::factory and
// the Runtime's script factory use.
//
// plugin_session.hpp comes first: it names hefesto::script unqualified,
// which hefesto::plugin::script hides once declared.
// Owner: SCRIPT (openspec/changes/m13-plugins design D3).

#pragma once

#include "bridge/plugin_session.hpp"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "hefesto/diag/sink.hpp"
#include "hefesto/plugin/bridge/services.hpp"
#include "hefesto/plugin/manifest/manifest.hpp"
#include "hefesto/plugin/registry/runtime.hpp"
#include "hefesto/plugin/script/codes.hpp"
#include "hefesto/plugin/script/script_plugin.hpp"

namespace hefesto::plugin::test {

inline const platform::Path kScriptRoot = "/plugins";

/// The manifest of a script plugin `id` with `prefix`.
inline nlohmann::ordered_json script_manifest(std::string_view id, std::string_view prefix,
                                              const std::vector<std::string>& permissions,
                                              const std::vector<std::string>& provides) {
  nlohmann::ordered_json m;
  m["schema"] = 1;
  m["id"] = id;
  m["name"] = "Script test";
  m["version"] = "1.0.0";
  m["prefix"] = prefix;
  m["kind"] = "script";
  m["api"] = {{"major", 1}, {"minorMin", 0}};
  m["entry"] = "main.tcl";
  m["provides"] = provides;
  m["permissions"] = permissions;
  m["license"] = "Apache-2.0";
  return m;
}

struct ScriptSpec {
  std::string id = "org.example.hello";
  std::string prefix = "hello";
  std::string script;
  std::vector<std::string> permissions = {"layout.read", "layout.write"};
  std::vector<std::string> provides = {"command"};
  bool developer_mode = true;
};

class ScriptFixture {
 public:
  explicit ScriptFixture(bool magic_compat = true) : session(magic_compat) {
    services.session = &session.session();
    services.commands = &session.commands();
    services.formats = &session.formats();
    services.project_root = "/work";
  }

  [[nodiscard]] platform::Path dir(std::string_view id) const { return kScriptRoot / std::string{id} / "1.0.0"; }

  /// Writes the plugin's files.
  registry::Discovered install(const ScriptSpec& spec) {
    const auto manifest = script_manifest(spec.id, spec.prefix, spec.permissions, spec.provides);
    REQUIRE(session.files().create_directories(dir(spec.id)).ok());
    REQUIRE(session.files().write_atomic(dir(spec.id) / "plugin.json", manifest.dump()).ok());
    REQUIRE(session.files().write_atomic(dir(spec.id) / "main.tcl", spec.script).ok());
    auto parsed = manifest::parse_manifest(manifest.dump());
    REQUIRE(parsed.ok());
    registry::Discovered d;
    d.manifest = std::move(parsed).value().manifest;
    d.dir = dir(spec.id);
    return d;
  }

  /// The script plugin's host for this session.
  [[nodiscard]] script::Host host(bool developer_mode = true) {
    script::Host h;
    h.files = &session.files();
    h.app_data = "/appdata";
    h.developer_mode = developer_mode;
    h.bridge = &services;
    h.editor = &session.editor();
    return h;
  }

  /// A host with only the file system: the rest comes from the Runtime.
  [[nodiscard]] script::Host host_with_files_only(platform::Path app_data, bool developer_mode) {
    script::Host h;
    h.files = &session.files();
    h.app_data = std::move(app_data);
    h.developer_mode = developer_mode;
    return h;
  }

  /// Loads a plugin (not initialized); fails the test when it cannot.
  script::ScriptPlugin& make(const ScriptSpec& spec) {
    discovered.push_back(std::make_unique<registry::Discovered>(install(spec)));
    granted.push_back(std::make_unique<std::vector<std::string>>(spec.permissions));
    auto made = script::make_instance(
        registry::LoadRequest{*discovered.back(), *granted.back(), &session.commands(), sink}, host(spec.developer_mode));
    REQUIRE(made.ok());
    instances.push_back(std::move(made).value());
    return *script::as_script_plugin(instances.back().get());
  }

  /// Loads and initializes a plugin; fails the test when init fails.
  script::ScriptPlugin& load(const ScriptSpec& spec) {
    script::ScriptPlugin& plugin = make(spec);
    auto status = plugin.init();
    if (!status) {
      FAIL("init failed: " << status.error().code << " " << status.error().text);
    }
    return plugin;
  }

  /// Shuts every plugin down (last first), as the Runtime does.
  void shutdown_all() {
    for (auto it = instances.rbegin(); it != instances.rend(); ++it) {
      (*it)->shutdown();
    }
    instances.clear();
  }

  ~ScriptFixture() { shutdown_all(); }
  ScriptFixture(const ScriptFixture&) = delete;
  ScriptFixture& operator=(const ScriptFixture&) = delete;

  /// Whether the sink saw a diagnostic with `code` whose text contains `part`.
  [[nodiscard]] bool saw(std::string_view code, std::string_view part = {}) const {
    for (const auto& d : sink.snapshot()) {
      if (d.code == code && d.text.find(part) != std::string::npos) {
        return true;
      }
    }
    return false;
  }

  PluginSession session;
  bridge::Services services;
  hefesto::diag::CollectingSink sink;
  std::vector<std::unique_ptr<registry::Discovered>> discovered;
  std::vector<std::unique_ptr<std::vector<std::string>>> granted;
  std::vector<std::unique_ptr<registry::Instance>> instances;
};

/// The first diagnostic of `r` with `code`, or null.
inline const hefesto::diag::Diagnostic* find_code(const hefesto::cmd::CommandResult& r, std::string_view code) {
  for (const auto& d : r.diagnostics) {
    if (d.code == code) {
      return &d;
    }
  }
  return nullptr;
}

}  // namespace hefesto::plugin::test
