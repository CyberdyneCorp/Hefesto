// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Discovery of installed plugins (capability plugin-packaging-and-
// distribution, Requirement "Discovery locations"; openspec/changes/
// m13-plugins design D8, task 6.1).
//
// Plugins are found only in the plugin roots, in order: the user root, the
// system roots (desktop only), the built-in table, then the extra roots
// (`--plugin-path`, the developer-mode setting). Each root holds
// `<id>/<version>/plugin.json` in installed form; when the same id and
// version appear in several roots, the first root wins. Locations are never
// read from environment variables (the host computes the standard roots;
// XDG_DATA_HOME is the platform's definition of the user data directory, not
// a plugin location), and no root is ever a project or document folder.
//
// Round 1 has no packages or signatures (R3): a plugin found in a user,
// system or extra root has trust `unsigned`; built-ins have trust `hefesto`.
//
// Owner: LOADER (m13-plugins design D3).

#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/plugin/loader/builtin_table.hpp"
#include "hefesto/plugin/manifest/manifest.hpp"

namespace hefesto::plugin::registry {

enum class RootKind : std::uint8_t { user, system, builtin, extra };
enum class Trust : std::uint8_t { hefesto, publisher, unsigned_ };

[[nodiscard]] std::string_view root_kind_name(RootKind kind) noexcept;
[[nodiscard]] std::string_view trust_name(Trust trust) noexcept;

struct Root {
  RootKind kind = RootKind::user;
  platform::Path path;
};

/// Which host asks for the standard roots: the system roots are scanned by
/// the desktop only (Requirement "Discovery locations").
enum class HostKind : std::uint8_t { desktop, cli };

/// The standard user and, for the desktop, system roots of a platform, as
/// the spec lists them. `home` is the user's home directory;
/// `xdg_data_home` the value of XDG_DATA_HOME on Linux (empty: unset,
/// giving ~/.local/share).
[[nodiscard]] std::vector<Root> standard_roots(std::string_view platform, const platform::Path& home,
                                               const platform::Path& xdg_data_home,
                                               HostKind host = HostKind::desktop);

/// The app-data directory of a platform, which holds `plugins/state.json`
/// (perm::StateStore): `$XDG_DATA_HOME/hefesto` (default
/// `~/.local/share/hefesto`) on Linux, `~/Library/Application
/// Support/Hefesto` on macOS, `Library/Application Support` inside the app
/// container on iPadOS; empty for another platform.
[[nodiscard]] platform::Path app_data_dir(std::string_view platform, const platform::Path& home,
                                          const platform::Path& xdg_data_home);

struct Discovered {
  manifest::Manifest manifest;
  RootKind root = RootKind::user;
  platform::Path dir;                         // <root>/<id>/<version>; empty for built-ins
  Trust trust = Trust::unsigned_;
  const loader::BuiltinEntry* builtin = nullptr;  // set for built-ins
};

struct DiscoveryResult {
  std::vector<Discovered> plugins;            // root order, then id, then version
  std::vector<hefesto::diag::Diagnostic> diagnostics;  // manifests refused or warned about
};

/// Scans the user and system roots of `roots` in their order, then the
/// built-in table, then the extra roots (RootKind::builtin entries of
/// `roots` are ignored: built-ins come from `builtins`).
[[nodiscard]] DiscoveryResult discover(platform::FileSystem& files, std::span<const Root> roots,
                                       std::span<const loader::BuiltinEntry> builtins,
                                       const manifest::ParseContext& context = {});

}  // namespace hefesto::plugin::registry
