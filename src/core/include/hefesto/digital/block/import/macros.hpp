// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// One entry of a LibreLane configuration's MACROS dictionary, read as data
// only (capability digital-flow-block-import "Import sources", "Untrusted
// block views"; LibreLane librelane/config/variable.py:69-189). JSON is read
// with nlohmann/json; YAML with a minimal block-mapping reader (mappings,
// sequences, flow sequences, plain and quoted scalars, comments) that CONFIG
// 8.1 replaces in round 2 with the span-keeping reader of Q-DIGITAL-28.
// Paths with `dir::` resolve against the configuration file's folder; any
// other preprocessor prefix (`ref::`, `refg::`, `expr::`, `pdk_dir::`, ...)
// skips that path with DIGITAL-BLOCK-010. The entry's `instances` are
// returned as data for PLACE. Limits of Q-DIGITAL-18: 16 MiB, nesting depth
// 64, 100,000 keys, 4,096 MACROS entries (DIGITAL-BLOCK-018).
//
// Owner: IMPORT.

#pragma once

#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/digital/block/import/import.hpp"
#include "hefesto/digital/limits.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::digital {

enum class ConfigSyntax : std::uint8_t { json, yaml };

struct MacroEntry {
  std::string name;
  std::map<std::string, std::vector<platform::Path>> views;  // gds, lef, vh, nl, pnl, spice, json_h
  std::map<std::string, std::map<std::string, std::vector<platform::Path>>> corners;  // lib, spef, sdf
  std::vector<MacroInstance> instances;
  std::vector<diag::Diagnostic> warnings;  // DIGITAL-BLOCK-010
};

/// The syntax of a configuration file by extension (.json, .yaml, .yml).
[[nodiscard]] std::optional<ConfigSyntax> config_syntax(const platform::Path& path);

/// Parses the MACROS entry `key` ("" = the only entry) of configuration text.
[[nodiscard]] diag::Outcome<MacroEntry> parse_macros_entry(std::string_view text, ConfigSyntax syntax,
                                                           const platform::Path& config_dir, std::string_view key,
                                                           const Limits& limits);

}  // namespace hefesto::digital
