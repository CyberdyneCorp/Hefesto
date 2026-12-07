// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The host-side form of a plugin command: its argument schema and the
// values parsed from a command line (capability plugin-api, requirements
// "Plugin commands in the command API", "Plugin command arguments and
// results"; Q-PLUGIN-12). The C structs of hefesto/plugin.h are read into
// these types once, at registration (bridge/register.cpp), so parsing,
// logging and result conversion never touch plugin memory.
//
// Owner: CMD (openspec/changes/m13-plugins design D3).

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace hefesto::plugin::bridge {

/// The argument types of "Plugin commands in the command API".
enum class ArgType : std::uint8_t { integer, real, string, boolean, coord, layer, cell, enumeration };

[[nodiscard]] std::string_view arg_type_name(ArgType type) noexcept;

struct ArgSpec {
  std::string name;  // without the leading '-'
  ArgType type = ArgType::string;
  bool required = false;
  /// The default as command-line text, parsed like a given value at call
  /// time (a `coord` or `layer` default depends on the session). nullopt:
  /// no default (the argument is left out of the call when not given).
  std::optional<std::string> default_text;
  std::vector<std::string> enum_values;  // enumeration only
};

struct Schema {
  std::vector<ArgSpec> args;  // in schema order
};

/// One parsed argument. `coord` is in internal units; `layer` is the
/// type's long name, `cell` and `enumeration` the given text.
struct ArgValue {
  using Data = std::variant<std::int64_t, double, bool, std::string>;
  ArgType type = ArgType::string;
  Data data;

  friend bool operator==(const ArgValue&, const ArgValue&) = default;
};

/// The arguments of one call in schema order; nullopt for an optional
/// argument that was neither given nor defaulted.
using ArgList = std::vector<std::optional<ArgValue>>;

/// A plugin command as the bridge keeps it.
struct CommandDesc {
  std::string prefix;  // the manifest prefix, e.g. "viafix"
  std::string name;    // e.g. "stitch"
  std::string synopsis;
  std::string help;
  bool mutates = false;
  Schema schema;

  /// `<prefix>::<name>`.
  [[nodiscard]] std::string full_name() const { return prefix + "::" + name; }
};

}  // namespace hefesto::plugin::bridge
