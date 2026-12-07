// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The PLUGIN-IO-* codes of the `import` and `export` commands (001-049)
// and of the format registry and host streams (050-099), listed in
// plugin/cmd/codes.inc, plugin/io/codes.inc and
// docs/diagnostics/codes/plugin.md, section IO. The registration caps use
// the ABI group's PLUGIN-REG-004 (kRegistrationLimit below names it).
// Owner: IO (openspec/changes/m13-plugins design D3).

#pragma once

#include <string_view>

namespace hefesto::plugin::io::codes {

// `import` / `export` (plugin/cmd/).
/// No plugin format has this id (the text names the built-in command when
/// the id is a built-in format).
inline constexpr std::string_view kUnknownFormat = "PLUGIN-IO-001";
/// Usage error of `import` or `export`.
inline constexpr std::string_view kUsage = "PLUGIN-IO-002";
/// The import input is larger than `plugins.import.maxBytes`; the plugin
/// was not called.
inline constexpr std::string_view kInputTooLarge = "PLUGIN-IO-003";
/// The export output passed `plugins.export.maxBytes`; the export failed.
inline constexpr std::string_view kOutputTooLarge = "PLUGIN-IO-004";
/// The importer or exporter returned an error status (an import is
/// rolled back; an export keeps the old file).
inline constexpr std::string_view kPluginFailed = "PLUGIN-IO-005";
/// The file could not be opened, read, written or renamed.
inline constexpr std::string_view kFileError = "PLUGIN-IO-006";
/// No cell to export: `-cell` names no loaded cell and there is no edit
/// cell.
inline constexpr std::string_view kNoCell = "PLUGIN-IO-007";

// Format registry and streams (plugin/io/).
/// A format descriptor is invalid: its id is not `<prefix>.<name>` with the
/// plugin's prefix, or its display name, extensions or data kind are bad.
inline constexpr std::string_view kBadFormat = "PLUGIN-IO-050";
/// A format id is already registered for that direction.
inline constexpr std::string_view kDuplicateFormat = "PLUGIN-IO-051";

/// The ABI group's registration-cap code (owner ABI, plugin/abi/codes.inc).
inline constexpr std::string_view kRegistrationLimit = "PLUGIN-REG-004";

}  // namespace hefesto::plugin::io::codes
