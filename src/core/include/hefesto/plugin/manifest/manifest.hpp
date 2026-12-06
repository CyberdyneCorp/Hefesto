// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The plugin manifest `plugin.json` (capability
// plugin-packaging-and-distribution, Requirement "Manifest format";
// plugin-api, Requirement "Plugin input limits", manifest row, Q-PLUGIN-16;
// openspec/changes/m13-plugins design D3, D14, tasks 5.1 and 5.3).
//
// parse_manifest() reads the bytes under the caps of Limits while it reads
// (size, nesting, duplicate keys, string length), then checks every key of
// the spec's table and applies the defaults. Refusals:
//   PLUGIN-MAN-001  `schema` is newer than this host supports
//   PLUGIN-MAN-002  a missing key, a wrong type, a broken rule or a cap,
//                   naming the key ("plugin.json" for the whole-file caps)
// An unknown top-level key gives a PLUGIN-MAN-003 warning and is ignored.
// The caps are identical with magic-compat ON and OFF (native capability).
//
// Owner: MANIFEST (m13-plugins design D3).

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/plugin/manifest/semver.hpp"

namespace hefesto::plugin::manifest {

/// The manifest schema this host reads.
inline constexpr int kManifestSchema = 1;

/// The platform names of manifests (`platforms`, `entry` keys).
inline constexpr std::string_view kPlatforms[] = {"linux-x86_64", "linux-aarch64", "macos-arm64"};
/// The extension-point ids of `provides` (plugin-api "Extension points").
inline constexpr std::string_view kExtensionPoints[] = {"command", "panel",   "importer",   "exporter",
                                                        "check",   "overlay", "pdk-adapter"};
/// Built-in Tcl namespaces a prefix may not take (plugin-api "Plugin
/// commands in the command API").
inline constexpr std::string_view kReservedNamespaces[] = {"magic", "hefesto", "tcl", "ns", "oo"};

/// The caps of Q-PLUGIN-16 (manifest row). Tests lower nothing; the struct
/// exists so the values are named once.
struct Limits {
  std::size_t max_bytes = std::size_t{1} << 20;  // 1 MiB
  std::size_t max_depth = 32;                    // JSON nesting (objects and arrays)
  std::size_t max_provides = 7;
  std::size_t max_permissions = 64;
  std::size_t max_dependencies = 64;
  std::size_t max_authors = 32;
  std::size_t max_author_chars = 256;
  std::size_t max_id_chars = 128;
  std::size_t max_name_chars = 64;
  std::size_t max_description_chars = 1000;
  /// Any other string value (license, homepage, entry paths, permissions).
  std::size_t max_string_bytes = 4096;
};

enum class Kind : std::uint8_t { native, script };

struct ApiRequirement {
  std::int64_t major = 0;
  std::int64_t minor_min = 0;
};

struct Dependency {
  std::string id;
  std::string range_text;
  Range range;
};

struct Manifest {
  int schema = kManifestSchema;
  std::string id;
  std::string name;
  SemVer version;
  std::string prefix;
  Kind kind = Kind::native;
  ApiRequirement api;
  std::string hefesto_text = "*";  // host version range; default `*`
  Range hefesto;
  /// Native: the declared platforms. Script: empty when omitted (every
  /// platform, iPadOS included).
  std::vector<std::string> platforms;
  std::map<std::string, std::string, std::less<>> native_entry;  // platform -> bin/<platform>/<lib>
  std::string script_entry;                                      // script: the entry .tcl path
  std::vector<std::string> provides;
  std::vector<std::string> permissions;
  std::vector<Dependency> dependencies;
  std::string license;
  std::vector<std::string> authors;
  std::string homepage;
  std::string description;

  [[nodiscard]] bool provides_point(std::string_view point) const;
  /// Script plugins without `platforms` run everywhere.
  [[nodiscard]] bool supports_platform(std::string_view platform) const;
};

/// Optional checks that need host state.
struct ParseContext {
  /// True when a prefix equals a built-in command name (PLUGIN-CMD-04);
  /// empty: only the reserved Tcl namespaces are checked.
  std::function<bool(std::string_view)> is_builtin_command;
};

struct ParsedManifest {
  Manifest manifest;
  std::vector<hefesto::diag::Diagnostic> warnings;  // PLUGIN-MAN-003 per unknown key
};

[[nodiscard]] hefesto::diag::Outcome<ParsedManifest> parse_manifest(std::string_view bytes, const Limits& limits = {},
                                                           const ParseContext& context = {});

/// The prefix rule alone (`^[a-z][a-z0-9_]{1,31}$`, not a reserved
/// namespace); used again at registration time.
[[nodiscard]] bool valid_prefix(std::string_view prefix);
/// The id rule (`^[a-z][a-z0-9-]*(\.[a-z0-9-]+){2,}$`, ≤ 128 characters).
[[nodiscard]] bool valid_id(std::string_view id, std::size_t max_chars = 128);

}  // namespace hefesto::plugin::manifest
