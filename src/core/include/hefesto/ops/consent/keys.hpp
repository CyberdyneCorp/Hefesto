// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The operations settings (capability hefesto-product-operations
// "Operations settings and consent", "Operations endpoints and offline
// operation"; Q-TAPEOUT-126, -135). The settings stack holds string values
// without a schema (app/settings_stack.hpp); this table is the operations
// keys' registration: their names, allowed values, defaults and layer rule.
// They are read from the user layer only; the site (administrator) layer
// may only restrict (ops::consent::resolve); a project file or the command
// line never sets them (a value there is ignored with OPS-CONSENT-001), and
// preference sync never carries them (excluded_from_sync).
//
// Owner: CONSENT.

#pragma once

#include <span>
#include <string_view>

namespace hefesto::ops::consent {

inline constexpr std::string_view kCrashReports = "privacy.crash-reports";  // ask | always | never (ask)
inline constexpr std::string_view kTelemetry = "privacy.telemetry";         // off | on (off)
inline constexpr std::string_view kUpdateCheck = "updates.check";           // on | off (on)
inline constexpr std::string_view kUpdateChannel = "updates.channel";       // stable | beta (stable)
inline constexpr std::string_view kCrashEndpoint = "ops.crash-endpoint";        // https URL (compiled default)
inline constexpr std::string_view kTelemetryEndpoint = "ops.telemetry-endpoint";  // https URL (compiled default)
inline constexpr std::string_view kUpdateFeed = "updates.feed-url";             // https URL (compiled default)

/// One operations setting: its allowed values (empty for a URL) and default.
struct KeyInfo {
  std::string_view name;
  std::span<const std::string_view> values;
  std::string_view default_value;
};

/// The seven operations settings, in the order above.
[[nodiscard]] std::span<const KeyInfo> operations_keys() noexcept;

/// The entry of `name`; nullptr when it is not an operations setting.
[[nodiscard]] const KeyInfo* find_key(std::string_view name) noexcept;

/// True for every operations setting: preference sync and preference
/// export never carry them (Q-TAPEOUT-126).
[[nodiscard]] bool excluded_from_sync(std::string_view name) noexcept;

}  // namespace hefesto::ops::consent
