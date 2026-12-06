// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// LibreLane installations (capability digital-flow-run "Flow installation",
// "PDK selection through the PDK manager", "Launch"; design D9; Q-DIGITAL-2,
// -9, -19, -22, -24, -25). Hefesto never bundles LibreLane: it drives the
// user's own installation. Installations, untested-version confirmations and
// consent live in the user layer of the settings stack (the preferences file),
// never in a project or design directory:
//   flow-installations       JSON array of installation objects
//   flow-untested-confirmed  JSON object: installation name -> confirmed versions
// Every value is read from the user layer only (app::SettingLayer::user).
//
// Owner: RUN.

#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/app/settings_stack.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/digital/run/host.hpp"
#include "hefesto/digital/run/limits.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::digital::install {

inline constexpr std::string_view kInstallationsSetting = "flow-installations";
inline constexpr std::string_view kUntestedSetting = "flow-untested-confirmed";
/// JSON object: canonical design path -> versions consented to (run/consent.hpp).
inline constexpr std::string_view kConsentSetting = "flow-consent";
/// The limit on simultaneous runs across all designs (default 1).
inline constexpr std::string_view kRunLimitSetting = "flow-run-limit";

enum class LaunchMode : std::uint8_t { native, nix, container };

[[nodiscard]] std::string_view mode_name(LaunchMode mode) noexcept;
[[nodiscard]] std::optional<LaunchMode> parse_mode(std::string_view word) noexcept;

struct Installation {
  std::string name;
  LaunchMode mode = LaunchMode::native;
  std::string target;  // executable path (native, container) or flake reference (nix)
  std::vector<std::pair<std::string, std::string>> overrides;  // environment, in the user's order
  std::string pdk_hashes;  // pdk_hashes.yaml path; "" = discovered (Q-DIGITAL-25)
  std::string version;     // the trimmed `--bare-version` output; "" = not queried yet

  friend bool operator==(const Installation&, const Installation&) = default;
};

/// The exact tested set compiled into Hefesto (Q-DIGITAL-19): byte-for-byte
/// comparison; a version joins only after DF-RUN-15 passes with it.
[[nodiscard]] const std::vector<std::string_view>& tested_versions() noexcept;
[[nodiscard]] bool is_tested(std::string_view version) noexcept;

/// The launch prefix ("Launch" item 1): `<exe>`, `nix run <ref> --`, or
/// `<exe> [--container-mount <dir>]... --containerized`.
[[nodiscard]] std::vector<std::string> launch_prefix(const Installation& installation,
                                                     const std::vector<std::string>& mounts);

/// The `--bare-version` query, run to completion with the 60 s timeout
/// (`<prefix> --bare-version`). The trimmed standard output, or
/// DIGITAL-RUN-002 with the standard error when it fails, times out or
/// prints nothing.
[[nodiscard]] diag::Outcome<std::string> query_version(run::FlowProcessHost& host, platform::FileSystem& fs,
                                                       run::Pacer& pacer, const Installation& installation,
                                                       const run::Environment& environment,
                                                       const platform::Path& scratch_dir,
                                                       const run::RunLimits& limits = {});

// ---- user settings ----

/// The registered installations (user layer only). DIGITAL-RUN-018 above the
/// settings limits; DIGITAL-RUN-002 for a malformed value.
[[nodiscard]] diag::Outcome<std::vector<Installation>> read_installations(const app::SettingsStack& stack,
                                                                          const run::RunLimits& limits = {});
/// The `flow-installations` value: sorted keys, no whitespace.
[[nodiscard]] std::string installations_json(const std::vector<Installation>& installations);
void write_installations(app::SettingsStack& stack, const std::vector<Installation>& installations);
[[nodiscard]] const Installation* find_installation(const std::vector<Installation>& installations,
                                                    std::string_view name) noexcept;

/// The once-per-installation-and-version confirmation of an untested version.
[[nodiscard]] bool untested_confirmed(const app::SettingsStack& stack, std::string_view name,
                                      std::string_view version);
void confirm_untested(app::SettingsStack& stack, std::string_view name, std::string_view version);

/// Writes the user layer's `flow-*` values to the preferences file, merging
/// with what the file holds (other values untouched).
[[nodiscard]] diag::Status persist_user_settings(platform::FileSystem& fs, const platform::Path& preferences,
                                                 const app::SettingsStack& stack);

// ---- pdk_hashes.yaml (Q-DIGITAL-25) ----

/// The installation's `pdk_hashes.yaml`: its configured path, else
/// `../lib/python3.*/site-packages/librelane/pdk_hashes.yaml` next to the
/// executable (native and container modes); nullopt when not found.
[[nodiscard]] std::optional<platform::Path> find_pdk_hashes(const Installation& installation,
                                                            platform::FileSystem& fs);
/// `family: <commit>` lines of pdk_hashes.yaml (comments and other lines skipped).
[[nodiscard]] std::map<std::string, std::string> parse_pdk_hashes(std::string_view text);

// ---- login environment (Q-DIGITAL-24) ----

/// `env -0` output: NUL-separated NAME=value entries.
[[nodiscard]] run::Environment parse_env0(std::string_view text);

/// The user's login environment: `<shell> -l -c 'env -0'` with an empty
/// standard input and the 10 s timeout (`shell` = $SHELL, else /bin/sh).
/// DIGITAL-RUN-018 above the 1 MiB output limit, DIGITAL-RUN-024 on any
/// other failure; the caller then uses the host's own environment.
[[nodiscard]] diag::Outcome<run::Environment> capture_login_environment(run::FlowProcessHost& host,
                                                                        platform::FileSystem& fs, run::Pacer& pacer,
                                                                        std::string shell,
                                                                        const platform::Path& scratch_dir,
                                                                        const run::RunLimits& limits = {});

}  // namespace hefesto::digital::install
