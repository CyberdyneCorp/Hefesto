// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Named-argument parsing of plugin commands (capability plugin-api,
// requirement "Plugin command arguments and results"; Q-PLUGIN-12):
// `-<name> <value>` pairs in any order, typed per the schema, defaults
// applied. Every refusal is PLUGIN-CMD-002 naming the argument, and is
// decided before any plugin code runs.
//
// Owner: CMD (openspec/changes/m13-plugins design D3, D10).

#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <string_view>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/plugin/bridge/schema.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::plugin::bridge {

/// "Plugin input limits": one string argument (any value word) is at most
/// 1 MiB, identical with magic-compat ON and OFF.
inline constexpr std::size_t kMaxStringArgBytes = std::size_t{1} << 20;

struct ParseContext {
  /// The session: `coord` uses its coordinate units (the `box` parser),
  /// `layer` its technology and `cell` its cell library. nullptr: `coord`
  /// takes plain internal units and `layer`/`cell` are refused.
  const editor::EditorState* editor = nullptr;
  bool magic_compat = true;
};

/// Parses `args` (the words after the command name) against `schema`.
[[nodiscard]] hefesto::diag::Outcome<ArgList> parse_args(const Schema& schema, std::span<const std::string> args,
                                                const ParseContext& context);

/// Parses one value word as `spec`'s type (also used for defaults).
[[nodiscard]] hefesto::diag::Outcome<ArgValue> parse_value(const ArgSpec& spec, std::string_view text,
                                                  const ParseContext& context);

/// True when `text` is well-formed UTF-8 without a NUL byte.
[[nodiscard]] bool valid_utf8_without_nul(std::string_view text) noexcept;

}  // namespace hefesto::plugin::bridge
