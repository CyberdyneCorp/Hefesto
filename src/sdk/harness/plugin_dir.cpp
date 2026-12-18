// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The plugin under test. Owner: HARNESS.

#include "plugin_dir.hpp"

#include <algorithm>
#include <fstream>
#include <optional>
#include <set>
#include <sstream>
#include <system_error>

#include "hefesto/plugin/manifest/manifest.hpp"

namespace hefesto::plugin_test {
namespace {

namespace fs = std::filesystem;
using plugin::manifest::Manifest;

std::optional<std::string> read_file(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return std::nullopt;
  }
  std::ostringstream text;
  text << in.rdbuf();
  return text.str();
}

std::variant<Manifest, PluginError> read_manifest(const fs::path& file) {
  const auto bytes = read_file(file);
  if (!bytes) {
    return PluginError{file.string() + ": cannot be read"};
  }
  auto parsed = plugin::manifest::parse_manifest(*bytes);
  if (!parsed.ok()) {
    return PluginError{file.string() + ": " + parsed.error().code + ": " + parsed.error().text};
  }
  return std::move(parsed).value().manifest;
}

// Every manifest of `id` under the roots (any version): its dependencies are
// resolved by the host, so the grants cover each version it may pick.
std::vector<Manifest> manifests_of(const std::string& id, const std::vector<fs::path>& roots) {
  std::vector<Manifest> found;
  for (const auto& root : roots) {
    std::error_code ec;
    for (const auto& version : fs::directory_iterator(root / id, ec)) {
      if (auto m = read_manifest(version.path() / "plugin.json"); std::holds_alternative<Manifest>(m)) {
        found.push_back(std::get<Manifest>(std::move(m)));
      }
    }
  }
  return found;
}

// The permissions of `top` and of every dependency reachable from it.
std::vector<std::string> closure_permissions(const Manifest& top, const std::vector<fs::path>& roots) {
  std::set<std::string> permissions(top.permissions.begin(), top.permissions.end());
  std::set<std::string> seen{top.id};
  std::vector<Manifest> pending{top};
  while (!pending.empty()) {
    const Manifest m = std::move(pending.back());
    pending.pop_back();
    for (const auto& dep : m.dependencies) {
      if (!seen.insert(dep.id).second) {
        continue;
      }
      for (auto& found : manifests_of(dep.id, roots)) {
        permissions.insert(found.permissions.begin(), found.permissions.end());
        pending.push_back(std::move(found));
      }
    }
  }
  return {permissions.begin(), permissions.end()};
}

}  // namespace

std::variant<PluginUnderTest, PluginError> locate_plugin(const fs::path& dir, const std::vector<fs::path>& extra_roots) {
  std::error_code ec;
  const fs::path absolute = fs::weakly_canonical(fs::absolute(dir, ec), ec);
  auto manifest = read_manifest(absolute / "plugin.json");
  if (auto* error = std::get_if<PluginError>(&manifest)) {
    return *error;
  }
  const Manifest& m = std::get<Manifest>(manifest);
  const std::string version = m.version.to_string();
  if (absolute.filename() != version || absolute.parent_path().filename() != m.id) {
    return PluginError{dir.string() + ": not in installed form: expected <root>/" + m.id + "/" + version +
                       "/plugin.json (hefesto_add_plugin stages it so; .hfplugin packages come with task 20.4)"};
  }
  PluginUnderTest plugin{m.id, version, absolute.parent_path().parent_path(), {}, {}};
  plugin.roots.push_back(plugin.root);
  for (const auto& extra : extra_roots) {
    plugin.roots.push_back(fs::absolute(extra, ec));
  }
  plugin.permissions = closure_permissions(m, plugin.roots);
  return plugin;
}

std::vector<std::string> plugin_arguments(const PluginUnderTest& plugin, const std::string* grants) {
  std::vector<std::string> args{"--developer-mode"};
  for (const auto& root : plugin.roots) {
    args.insert(args.end(), {"--plugin-path", root.string()});
  }
  args.insert(args.end(), {"--plugin", plugin.id});
  std::string list;
  if (grants != nullptr) {
    list = *grants;
  } else {
    for (const auto& p : plugin.permissions) {
      list += (list.empty() ? "" : ",") + p;
    }
  }
  args.insert(args.end(), {"--yes-permissions", list});
  return args;
}

}  // namespace hefesto::plugin_test
