// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The static table of built-in plugins (capability plugin-security-and-
// platforms, Requirement "Built-in plugin table"; Q-PLUGIN-26;
// openspec/changes/m13-plugins design D7, task 6.8).
//
// CMake reads HEFESTO_BUILTIN_PLUGINS (empty in Desktop 1.0 release builds),
// compiles each listed plugin with -DHF_BUILTIN_PREFIX=<prefix> (its entry
// becomes hf_plugin_entry_<prefix>), embeds its manifest, and generates a
// builtin_table.cpp defining builtin_plugins() for the executable that asks
// for it (src/core/src/plugin/loader/builtin_table.cmake). The core never
// calls builtin_plugins() itself: the host passes the table to the Runtime
// (plugin::Services::builtins), so the core library links without one.
// Built-ins go through the same manifest validation, lifecycle and
// permission checks as other plugins, with trust `hefesto`.
//
// Owner: LOADER (m13-plugins design D3).

#pragma once

#include <span>
#include <string_view>

#include "hefesto/plugin/loader/entry.hpp"

namespace hefesto::plugin::loader {

struct BuiltinEntry {
  std::string_view prefix;         // the manifest prefix (the entry's suffix)
  std::string_view manifest_json;  // the embedded plugin.json
  EntryFunction entry = nullptr;   // hf_plugin_entry_<prefix>
};

/// The executable's table (generated); empty unless HEFESTO_BUILTIN_PLUGINS
/// lists plugins for that executable.
[[nodiscard]] std::span<const BuiltinEntry> builtin_plugins() noexcept;

}  // namespace hefesto::plugin::loader
