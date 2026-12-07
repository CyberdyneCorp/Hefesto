// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Discovery of installed plugins (plugin/registry/discovery.hpp).
// Owner: LOADER (m13-plugins design D3, D8).

#include "hefesto/plugin/registry/discovery.hpp"

#include <set>
#include <utility>

#include "hefesto/plugin/registry/codes.hpp"

namespace hefesto::plugin::registry {

namespace {

using platform::Path;

class Scanner {
 public:
  Scanner(platform::FileSystem& files, const manifest::ParseContext& context) : files_(files), context_(context) {}

  void scan_root(const Root& root) {
    auto ids = files_.list(root.path);
    if (!ids) {
      return;  // a missing root is not an error
    }
    for (const Path& id_dir : ids.value()) {
      auto versions = files_.list(id_dir);
      if (!versions) {
        continue;
      }
      for (const Path& version_dir : versions.value()) {
        scan_version(root.kind, id_dir.filename().string(), version_dir);
      }
    }
  }

  void add_builtins(std::span<const loader::BuiltinEntry> builtins) {
    for (const auto& entry : builtins) {
      const std::string where = "built-in plugin " + std::string{entry.prefix};
      auto parsed = manifest::parse_manifest(entry.manifest_json, {}, context_);
      if (!parsed) {
        report(parsed.error(), where);
        continue;
      }
      add({std::move(parsed).value().manifest, RootKind::builtin, {}, Trust::hefesto, &entry});
    }
  }

  [[nodiscard]] DiscoveryResult take() { return std::move(result_); }

 private:
  void scan_version(RootKind kind, const std::string& id_name, const Path& dir) {
    const Path file = dir / "plugin.json";
    if (!files_.exists(file)) {
      return;
    }
    const auto bytes = files_.read_at_most(file, manifest::Limits{}.max_bytes + 1);
    if (!bytes) {
      report(bytes.error(), file.string());
      return;
    }
    auto parsed = manifest::parse_manifest(bytes.value(), {}, context_);
    if (!parsed) {
      report(parsed.error(), file.string());
      return;
    }
    for (const auto& w : parsed.value().warnings) {
      report(w, file.string());
    }
    manifest::Manifest& m = parsed.value().manifest;
    if (m.id != id_name || m.version.to_string() != dir.filename().string()) {
      report(hefesto::diag::make(codes::kLoadDirectory, "manifest names " + m.id + " " + m.version.to_string() +
                                                   " but lies in " + id_name + "/" + dir.filename().string() +
                                                   "; not loaded"),
             file.string());
      return;
    }
    add({std::move(m), kind, dir, Trust::unsigned_, nullptr});
  }

  void add(Discovered d) {
    // The first root holding an id and version wins.
    if (seen_.insert(d.manifest.id + "@" + d.manifest.version.to_string()).second) {
      result_.plugins.push_back(std::move(d));
    }
  }

  void report(hefesto::diag::Diagnostic d, const std::string& where) {
    d.location = hefesto::diag::SourceLocation{where, 0};
    result_.diagnostics.push_back(std::move(d));
  }

  platform::FileSystem& files_;
  const manifest::ParseContext& context_;
  std::set<std::string> seen_;
  DiscoveryResult result_;
};

}  // namespace

std::string_view root_kind_name(RootKind kind) noexcept {
  switch (kind) {
    case RootKind::user: return "user";
    case RootKind::system: return "system";
    case RootKind::builtin: return "built-in";
    case RootKind::extra: return "extra";
  }
  return "user";
}

std::string_view trust_name(Trust trust) noexcept {
  switch (trust) {
    case Trust::hefesto: return "hefesto";
    case Trust::publisher: return "publisher";
    case Trust::unsigned_: return "unsigned";
  }
  return "unsigned";
}

namespace {

std::vector<Root> all_standard_roots(std::string_view platform, const Path& home, const Path& xdg_data_home) {
  if (platform.starts_with("linux-")) {
    return {{RootKind::user, app_data_dir(platform, home, xdg_data_home) / "plugins"},
            {RootKind::system, "/usr/share/hefesto/plugins"},
            {RootKind::system, "/usr/local/share/hefesto/plugins"}};
  }
  if (platform.starts_with("macos-")) {
    return {{RootKind::user, app_data_dir(platform, home, xdg_data_home) / "Plugins"},
            {RootKind::system, "/Library/Application Support/Hefesto/Plugins"}};
  }
  if (platform.starts_with("ipados-")) {
    return {{RootKind::user, app_data_dir(platform, home, xdg_data_home) / "Plugins"}};
  }
  return {};
}

}  // namespace

Path app_data_dir(std::string_view platform, const Path& home, const Path& xdg_data_home) {
  if (platform.starts_with("linux-")) {
    const Path data = xdg_data_home.empty() ? home / ".local" / "share" : xdg_data_home;
    return data / "hefesto";
  }
  if (platform.starts_with("macos-")) {
    return home / "Library" / "Application Support" / "Hefesto";
  }
  if (platform.starts_with("ipados-")) {
    return home / "Library" / "Application Support";  // home: the app container
  }
  return {};
}

std::vector<Root> standard_roots(std::string_view platform, const Path& home, const Path& xdg_data_home,
                                 HostKind host) {
  std::vector<Root> roots = all_standard_roots(platform, home, xdg_data_home);
  if (host == HostKind::cli) {
    std::erase_if(roots, [](const Root& r) { return r.kind == RootKind::system; });
  }
  return roots;
}

DiscoveryResult discover(platform::FileSystem& files, std::span<const Root> roots,
                         std::span<const loader::BuiltinEntry> builtins, const manifest::ParseContext& context) {
  Scanner scanner(files, context);
  for (const auto& root : roots) {
    if (root.kind == RootKind::user || root.kind == RootKind::system) {
      scanner.scan_root(root);
    }
  }
  scanner.add_builtins(builtins);
  for (const auto& root : roots) {
    if (root.kind == RootKind::extra) {
      scanner.scan_root(root);
    }
  }
  return scanner.take();
}

}  // namespace hefesto::plugin::registry
