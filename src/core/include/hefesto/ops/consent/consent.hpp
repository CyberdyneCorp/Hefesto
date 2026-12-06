// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Consent resolution and the first-launch state (capability
// hefesto-product-operations "Operations settings and consent";
// openspec/changes/m13-operations design D5, Q-TAPEOUT-126, -127):
// - each operations setting comes from the user layer, else its default;
// - the site (administrator) layer can only restrict: `never` or `ask` for
//   crash reports, `off` for telemetry and update checks, `stable` for the
//   channel; it never turns sending on;
// - project, PDK and session (command line) values are ignored with
//   OPS-CONSENT-001;
// - until the first-launch "Privacy and updates" sheet is answered or
//   closed, network_allowed() is false for every operation; the headless
//   CLI never shows the sheet and follows the settings.
//
// Owner: CONSENT.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/app/settings_stack.hpp"
#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::ops::consent {

enum class CrashMode : std::uint8_t { ask, always, never };
enum class Channel : std::uint8_t { stable, beta };
/// Where an effective value came from; `administrator` when the site layer
/// restricted it (Settings shows it as locked).
enum class Source : std::uint8_t { builtin_default, user, administrator };
enum class Operation : std::uint8_t { crash_report, telemetry, update_check };
enum class Key : std::uint8_t { crash_reports, telemetry, update_check, update_channel };

[[nodiscard]] std::string_view crash_mode_name(CrashMode mode) noexcept;
[[nodiscard]] std::string_view channel_name(Channel channel) noexcept;
[[nodiscard]] std::string_view source_name(Source source) noexcept;
[[nodiscard]] std::optional<CrashMode> parse_crash_mode(std::string_view text) noexcept;
[[nodiscard]] std::optional<Channel> parse_channel(std::string_view text) noexcept;

/// Cap of the site settings file (the same 64 KiB as the other small
/// operations files).
inline constexpr std::size_t kSiteFileLimit = 64 * 1024;

/// The site (administrator) layer: a flat JSON object of string values.
/// A malformed file restricts every operations setting (fail closed).
struct SiteLayer {
  std::map<std::string, std::string, std::less<>> values;
  bool malformed = false;
};

/// Reads the site file text (nullopt: no file). A malformed or oversized
/// file yields `malformed` and OPS-CONSENT-004 in `warnings`.
[[nodiscard]] SiteLayer read_site_layer(std::optional<std::string_view> text, std::vector<diag::Diagnostic>& warnings);

/// The site settings file: /Library/Application Support/Hefesto/site.json
/// on macOS, /etc/hefesto/site.json elsewhere.
[[nodiscard]] platform::Path default_site_file();

/// The first-launch sheet's state (`<state>/ops/first-launch.json`,
/// `{"answered":true,"version":1}`). `headless` is set by the CLI, which
/// never shows the sheet.
struct FirstLaunchState {
  bool answered = false;
  bool headless = false;
};

/// Reads the state file text (nullopt: no file yet, the sheet is due). A
/// malformed file counts as not answered, with OPS-CONSENT-003.
[[nodiscard]] FirstLaunchState read_first_launch(std::optional<std::string_view> text,
                                                 std::vector<diag::Diagnostic>& warnings);
/// The state file text once the sheet was answered or closed.
[[nodiscard]] std::string first_launch_text();

/// The effective operations consent.
struct Consent {
  CrashMode crash = CrashMode::ask;
  bool telemetry = false;
  bool update_checks = true;
  Channel channel = Channel::stable;
  bool first_launch_answered = false;
  std::array<Source, 4> sources{};

  [[nodiscard]] Source source_of(Key key) const noexcept { return sources[static_cast<std::size_t>(key)]; }
  /// False before the first-launch sheet is answered or closed; then true
  /// when the setting allows the operation (`ask` allows a crash report
  /// that the user sends once).
  [[nodiscard]] bool network_allowed(Operation operation) const noexcept;
};

/// Resolves the four consent settings. Invalid user values fall back to the
/// default with OPS-CONSENT-002 in `warnings` (when given).
[[nodiscard]] Consent resolve(const app::SettingsStack& settings, const SiteLayer& site, const FirstLaunchState& state,
                              std::vector<diag::Diagnostic>* warnings = nullptr);

/// OPS-CONSENT-001 for each operations setting that a layer other than the
/// user layer sets (project file, PDK startup data, command line).
[[nodiscard]] std::vector<diag::Diagnostic> ignored_layer_values(const app::SettingsStack& settings);

}  // namespace hefesto::ops::consent
