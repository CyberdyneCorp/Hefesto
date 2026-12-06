// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The PLUGIN-CMD-* codes of the command bridge (listed in
// plugin/bridge/codes.inc and docs/diagnostics/codes/plugin.md, section
// CMD). Owner: CMD (openspec/changes/m13-plugins design D3).

#pragma once

#include <string_view>

namespace hefesto::plugin::bridge::codes {

/// The plugin's handler returned an error status; a mutating command's
/// edits were rolled back.
inline constexpr std::string_view kCommandFailed = "PLUGIN-CMD-001";
/// An argument is unknown, repeated, missing, without a value, too long, or
/// does not parse as its type; the handler was not called.
inline constexpr std::string_view kBadArgument = "PLUGIN-CMD-002";
/// `run_command` from a thread other than the command thread.
inline constexpr std::string_view kWrongThread = "PLUGIN-CMD-003";
/// A result past 1 000 000 list elements or 64 MiB of text.
inline constexpr std::string_view kResultTooLarge = "PLUGIN-CMD-004";
/// More than 1 000 000 commands run by one plugin callback.
inline constexpr std::string_view kTooManyCommands = "PLUGIN-CMD-005";
/// `run_command` nested deeper than 16 levels.
inline constexpr std::string_view kRecursion = "PLUGIN-CMD-006";
/// `run_command` given an empty line, several commands, a refused command
/// class, or an unknown command.
inline constexpr std::string_view kRunRefused = "PLUGIN-CMD-007";

}  // namespace hefesto::plugin::bridge::codes
