// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Per-plugin limits of script plugins (capability
// plugin-security-and-platforms, Requirements "Script plugin sandbox" and
// "Script plugin memory accounting"; openspec/changes/m13-plugins design
// D4 settings keys, D19; Q-PLUGIN-27, Q-PLUGIN-55, Q-PLUGIN-56).
//
//   plugins.script.timeLimitSeconds.<id>   wall time of one callback,
//                                          10 s by default, 1-600 s
//   plugins.script.memoryLimitMiB.<id>     bytes the plugin's callbacks hold
//                                          through Tcl's allocator, 512 MiB
//                                          by default, 16-16384 MiB
//
// A whole number outside its range is clamped to the nearest bound and a
// value that is not a whole number is ignored (the default applies); either
// way PLUGIN-SCR-004 names the key, the text and the value used
// (Q-PLUGIN-55, -56: native behaviour, the same in both magic-compat modes).
// There is no central settings table yet: the keys and defaults are the
// constants below (as io/streams.hpp does for plugins.import.maxBytes).
//
// Owner: SCRIPT (m13-plugins design D3).

#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"

namespace hefesto::app {
class SettingsStack;
}

namespace hefesto::plugin::script {

inline constexpr std::string_view kTimeLimitSettingPrefix = "plugins.script.timeLimitSeconds.";
inline constexpr std::string_view kMemoryLimitSettingPrefix = "plugins.script.memoryLimitMiB.";

inline constexpr std::int64_t kDefaultTimeLimitSeconds = 10;
inline constexpr std::int64_t kMinTimeLimitSeconds = 1;
inline constexpr std::int64_t kMaxTimeLimitSeconds = 600;

inline constexpr std::int64_t kDefaultMemoryLimitMiB = 512;
inline constexpr std::int64_t kMinMemoryLimitMiB = 16;
inline constexpr std::int64_t kMaxMemoryLimitMiB = 16384;

/// One limit setting's rule.
struct LimitRule {
  std::string_view key_prefix;
  std::int64_t fallback = 0;
  std::int64_t min = 0;
  std::int64_t max = 0;
  std::string_view unit;  // "s", "MiB"
};

inline constexpr LimitRule kTimeLimitRule{kTimeLimitSettingPrefix, kDefaultTimeLimitSeconds, kMinTimeLimitSeconds,
                                          kMaxTimeLimitSeconds, "s"};
inline constexpr LimitRule kMemoryLimitRule{kMemoryLimitSettingPrefix, kDefaultMemoryLimitMiB, kMinMemoryLimitMiB,
                                            kMaxMemoryLimitMiB, "MiB"};

/// The value of one setting text under `rule` for plugin `id`; `text`
/// nullopt (no setting) is the default without a warning.
struct LimitValue {
  std::int64_t value = 0;
  std::optional<hefesto::diag::Diagnostic> warning;  // PLUGIN-SCR-004
};
[[nodiscard]] LimitValue limit_value(const LimitRule& rule, std::string_view id,
                                     const std::optional<std::string>& text);

/// The limits of plugin `id` for this session.
struct Limits {
  std::chrono::seconds time{kDefaultTimeLimitSeconds};
  std::uint64_t memory_bytes = static_cast<std::uint64_t>(kDefaultMemoryLimitMiB) << 20U;
  std::vector<hefesto::diag::Diagnostic> warnings;  // PLUGIN-SCR-004, one per rejected setting
};

/// Reads both settings of `id` from `settings` (null: the defaults).
[[nodiscard]] Limits resolve_limits(const app::SettingsStack* settings, std::string_view id);

}  // namespace hefesto::plugin::script
