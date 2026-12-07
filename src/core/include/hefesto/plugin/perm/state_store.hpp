// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The grant and state store (capability plugin-security-and-platforms,
// Requirements "Grant and state store" and "Consent UI"; Q-PLUGIN-19;
// openspec/changes/m13-plugins design D13).
//
// One file `<app data>/plugins/state.json`, schema 1, at most 4 MiB,
// written atomically (platform::FileSystem::write_atomic), never synced
// between devices (it is not a preferences file: the preference export of
// app/settings_layers.hpp never reads it). Format, keys in byte order:
//
//   {"plugins": {"org.example.viafix": {"enabled": true,
//                                        "grant": {"date": "2026-12-06",
//                                                  "keyId": "K1",
//                                                  "kind": "native",
//                                                  "permissions": ["layout.read"]},
//                                        "pinnedVersion": "1.2.0"}},
//    "schema": 1}
//
// A grant records the sorted permission set, the signing key id (or
// `unsigned`), the kind (native, script, builtin) and the date; consent is
// asked again when the plan adds a permission, changes the key or changes
// the kind. Reading: the size cap first, then JSON nesting at most 32, then
// the shape; anything else is PLUGIN-SEC-002 and nothing is used. Unknown
// keys are ignored. Limits are the same in both magic-compat modes.
//
// Owner: PERM.

#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/plugin/perm/permission.hpp"

namespace hefesto::plugin::perm {

inline constexpr std::size_t kMaxStateBytes = 4 * 1024 * 1024;
inline constexpr std::size_t kMaxStateNesting = 32;
inline constexpr int kStateSchema = 1;
/// The key id of an unsigned plugin's grant.
inline constexpr std::string_view kUnsignedKey = "unsigned";

struct Grant {
  std::vector<std::string> permissions;  // canonical strings, sorted
  std::string key_id{kUnsignedKey};
  std::string kind = "native";  // native | script | builtin
  std::string date;             // YYYY-MM-DD

  /// Whether this grant still covers a plugin asking for `requested`,
  /// signed with `key_id`, of kind `kind` (design "Area contracts":
  /// Grants::covers).
  [[nodiscard]] bool covers(const PermissionSet& requested, std::string_view key_id_now,
                            std::string_view kind_now) const;

  friend bool operator==(const Grant&, const Grant&) = default;
};

/// Why consent must be asked (Requirement "Consent UI").
enum class ConsentReason : std::uint8_t { none, first_time, permissions_added, key_changed, kind_changed };

[[nodiscard]] std::string_view consent_reason_name(ConsentReason reason) noexcept;

/// What the consent sheet must say for a plugin asking for `requested` with
/// `key_id` and `kind`, given its stored grant (none when never granted).
[[nodiscard]] ConsentReason consent_needed(const std::optional<Grant>& grant, const PermissionSet& requested,
                                           std::string_view key_id, std::string_view kind);

/// A new grant of `requested` for `key_id`, `kind`, dated `date`.
[[nodiscard]] Grant make_grant(const PermissionSet& requested, std::string_view key_id, std::string_view kind,
                               std::string_view date);

struct PluginState {
  bool enabled = true;
  std::optional<std::string> pinned_version;
  std::optional<Grant> grant;

  friend bool operator==(const PluginState&, const PluginState&) = default;
};

struct State {
  std::map<std::string, PluginState, std::less<>> plugins;

  friend bool operator==(const State&, const State&) = default;
};

/// Parses state.json bytes (PLUGIN-SEC-002 on any failure).
[[nodiscard]] hefesto::diag::Outcome<State> parse_state(std::string_view bytes);
/// The canonical file text (keys in byte order, one line, trailing newline).
[[nodiscard]] std::string serialize_state(const State& state);

class StateStore {
 public:
  /// The store is never synced between devices.
  static constexpr bool kSynced = false;

  /// `app_data` is the host's app-data directory.
  StateStore(platform::FileSystem& fs, platform::Path app_data);

  /// `<app data>/plugins/state.json`.
  [[nodiscard]] const platform::Path& path() const noexcept { return path_; }
  /// The stored state; an empty State when the file does not exist.
  [[nodiscard]] hefesto::diag::Outcome<State> load();
  /// Writes `state` atomically, creating `<app data>/plugins/`;
  /// PLUGIN-SEC-002 when the text would exceed 4 MiB (nothing written).
  [[nodiscard]] hefesto::diag::Status save(const State& state);

 private:
  platform::FileSystem& fs_;
  platform::Path path_;
};

}  // namespace hefesto::plugin::perm
