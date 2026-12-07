// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Reading a plugin's hf_command_desc into a CommandDesc (capability
// plugin-api, requirements "Stable C ABI", "Plugin commands in the command
// API", "Plugin input limits"): every struct within its struct_size, every
// string checked (UTF-8, no NUL, 4 KiB; help 64 KiB), the name rule
// `[a-z][a-z0-9_]{0,47}` (PLUGIN-REG-002), 32 arguments, 256 enum values
// of 64 bytes (PLUGIN-REG-004), known types and unique argument names
// (PLUGIN-REG-005). Used by host->register_command and by
// fuzz_plugin_abi_desc. Owner: CMD (openspec/changes/m13-plugins design
// D3, D10).

#pragma once

#include <string_view>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/plugin.h"
#include "hefesto/plugin/bridge/schema.hpp"

namespace hefesto::plugin::bridge {

/// The rule of a command or argument name.
[[nodiscard]] bool valid_command_name(std::string_view name) noexcept;

/// The CommandDesc of `raw` for plugin `prefix` (the handler and user
/// pointer are read by the caller).
[[nodiscard]] hefesto::diag::Outcome<CommandDesc> read_command_desc(const hf_command_desc* raw,
                                                                    std::string_view prefix);

}  // namespace hefesto::plugin::bridge
