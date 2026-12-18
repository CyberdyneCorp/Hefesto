// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The PLUGIN-SCR-* codes of script plugins (listed in
// plugin/script/codes.inc and docs/diagnostics/codes/plugin.md, section
// SCR). Owner: SCRIPT (openspec/changes/m13-plugins design D3, D19).

#pragma once

#include <string_view>

namespace hefesto::plugin::script::codes {

/// A script plugin's callback (a command, an importer, an exporter, init or
/// shutdown) raised a Tcl error; the text names the plugin, the callback,
/// the entry script and the line.
inline constexpr std::string_view kScriptError = "PLUGIN-SCR-001";
/// A callback ran past the plugin's time limit (text `plugin time limit
/// exceeded`; plugin-security-and-platforms "Script plugin sandbox").
inline constexpr std::string_view kTimeLimit = "PLUGIN-SCR-002";
/// A callback passed the plugin's memory limit (text `plugin memory limit
/// exceeded`); the interpreter is deleted and recreated and init re-run
/// ("Script plugin memory accounting", Q-PLUGIN-27).
inline constexpr std::string_view kMemoryLimit = "PLUGIN-SCR-003";
/// A `plugins.script.timeLimitSeconds.<id>` or `.memoryLimitMiB.<id>`
/// value outside its range (clamped) or not a whole number (default used).
inline constexpr std::string_view kSettingValue = "PLUGIN-SCR-004";
/// A `hefesto::plugin::*` call with malformed words: a wrong word count, an
/// unknown option, handle or severity, a number that does not parse, or a
/// result past its cap.
inline constexpr std::string_view kBadCall = "PLUGIN-SCR-005";
/// A script plugin cannot be loaded: no session to run it in, or its entry
/// script cannot be read.
inline constexpr std::string_view kCannotLoad = "PLUGIN-SCR-006";
/// A developer-mode reload was asked outside developer mode.
inline constexpr std::string_view kReloadRefused = "PLUGIN-SCR-007";
/// The plugin's init failed again after a memory reset; the plugin is
/// failed until it is reloaded or re-enabled.
inline constexpr std::string_view kResetFailed = "PLUGIN-SCR-008";

}  // namespace hefesto::plugin::script::codes
