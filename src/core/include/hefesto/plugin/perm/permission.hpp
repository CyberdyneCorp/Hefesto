// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Plugin permissions (capability plugin-security-and-platforms, Requirement
// "Permissions"; openspec/changes/m13-plugins design D13). The strings are
// exactly those of the requirement's table:
//
//   layout.read  layout.write  project.read  project.write
//   files.read:user-picked  files.read:plugin-data
//   files.write:user-picked  files.write:plugin-data
//   simulation.read  simulation.run  pdk.read  pdk.adapter
//   ui.panel  ui.overlay  network:<host>  process.exec  clipboard
//
// `network:<host>` names one exact host: lowercase LDH labels (a-z, 0-9,
// '-', not at either end of a label), each 1..63 bytes, at most 253 bytes in
// all, no wildcard, no trailing dot, no IDNA processing. `process.exec?`
// marks process.exec optional (Requirement "Platform matrix": on iPadOS
// the permission is then seen as denied); the marker is accepted on
// process.exec only. Anything else is refused with PLUGIN-SEC-006.
//
// Owner: PERM.

#pragma once

#include <compare>
#include <cstdint>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::plugin::perm {

enum class Kind : std::uint8_t {
  layout_read,
  layout_write,
  project_read,
  project_write,
  files_read_user_picked,
  files_read_plugin_data,
  files_write_user_picked,
  files_write_plugin_data,
  simulation_read,
  simulation_run,
  pdk_read,
  pdk_adapter,
  ui_panel,
  ui_overlay,
  network,
  process_exec,
  clipboard,
};

/// The permission string of `kind` ("layout.write"; "network" for network).
[[nodiscard]] std::string_view kind_name(Kind kind) noexcept;

/// Whether `host` is a valid `network:<host>` host (see the file comment).
[[nodiscard]] bool valid_network_host(std::string_view host) noexcept;

struct Permission {
  Kind kind = Kind::layout_read;
  std::string host;       // network only
  bool optional = false;  // `process.exec?`

  /// The canonical string: "layout.read", "network:api.example.org",
  /// "process.exec?".
  [[nodiscard]] std::string text() const;

  /// Parses one permission string; PLUGIN-SEC-006 naming it otherwise.
  [[nodiscard]] static hefesto::diag::Outcome<Permission> parse(std::string_view text);

  friend bool operator==(const Permission&, const Permission&) = default;
  friend auto operator<=>(const Permission&, const Permission&) = default;
};

/// The permissions declared by, or granted to, one plugin. Duplicates are
/// kept once. Never inherited through dependencies: each plugin's slot holds
/// its own set.
class PermissionSet {
 public:
  PermissionSet() = default;

  /// Parses every string; the first malformed one fails with PLUGIN-SEC-006.
  [[nodiscard]] static hefesto::diag::Outcome<PermissionSet> parse(std::span<const std::string> texts);
  /// Every permission of the table except network hosts and the optional
  /// marker (tests and the "every permission" scenarios).
  [[nodiscard]] static PermissionSet all_fixed();

  void add(Permission permission);

  /// Whether the set allows `kind`. For Kind::network use covers_host().
  /// An optional permission (`process.exec?`) covers its kind; the platform
  /// filter (for_platform) removes it where it is denied.
  [[nodiscard]] bool covers(Kind kind) const noexcept;
  /// Whether `network:<host>` is granted for exactly this host.
  [[nodiscard]] bool covers_host(std::string_view host) const noexcept;
  /// covers() or covers_host() as `permission` asks.
  [[nodiscard]] bool covers(const Permission& permission) const noexcept;

  /// The set as seen on `platform` ("ipados-arm64": optional permissions
  /// dropped; elsewhere unchanged).
  [[nodiscard]] PermissionSet for_platform(std::string_view platform) const;

  /// Canonical strings in byte order (the grant key of state.json).
  [[nodiscard]] std::vector<std::string> sorted_texts() const;

  [[nodiscard]] bool empty() const noexcept { return items_.empty(); }
  [[nodiscard]] std::size_t size() const noexcept { return items_.size(); }
  [[nodiscard]] auto begin() const noexcept { return items_.begin(); }
  [[nodiscard]] auto end() const noexcept { return items_.end(); }

  friend bool operator==(const PermissionSet&, const PermissionSet&) = default;

 private:
  std::set<Permission> items_;
};

}  // namespace hefesto::plugin::perm
