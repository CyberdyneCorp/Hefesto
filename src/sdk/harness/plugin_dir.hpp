// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The plugin under test (task 16.1): one plugin in installed form,
// `<root>/<id>/<version>/plugin.json`, whose root is given to hefesto-cli as
// `--plugin-path` together with the roots of its dependencies. The session's
// enabled set is the plugin plus its dependencies (`--plugin <id>`), and the
// grants are the permissions they declare unless --yes-permissions is given
// (Q-PLUGIN-65). `.hfplugin` packages come with the packaging round (task 20.4).
//
// Owner: HARNESS.

#pragma once

#include <filesystem>
#include <string>
#include <variant>
#include <vector>

namespace hefesto::plugin_test {

struct PluginUnderTest {
  std::string id;
  std::string version;
  std::filesystem::path root;                 // <root> of <root>/<id>/<version>
  std::vector<std::filesystem::path> roots;   // root first, then the --plugin-path roots
  std::vector<std::string> permissions;       // declared by the plugin and its dependencies, sorted, unique
};

struct PluginError {
  std::string message;
};

/// Reads `<dir>/plugin.json` and checks the installed form; `extra_roots`
/// are searched (after the plugin's own root) for its dependencies.
[[nodiscard]] std::variant<PluginUnderTest, PluginError> locate_plugin(
    const std::filesystem::path& dir, const std::vector<std::filesystem::path>& extra_roots);

/// The hefesto-cli arguments that load the plugin: developer mode, the
/// roots, `--plugin <id>` and the grants (`grants`, else the declared ones).
[[nodiscard]] std::vector<std::string> plugin_arguments(const PluginUnderTest& plugin, const std::string* grants);

}  // namespace hefesto::plugin_test
