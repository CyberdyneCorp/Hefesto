// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Plugin command results and the canonical log line (capability
// plugin-api, requirements "Plugin command arguments and results", "Plugin
// input limits"; Q-PLUGIN-13, Q-PLUGIN-16).
//
// Results: `none` is the empty string, `int` decimal, `double` the
// shortest text that reads back to the same value with `.0` appended to an
// integral value, `string` unchanged, a list a Tcl list with Tcl's quoting.
// The log line is `<prefix>::<name>` followed by every argument, given or
// defaulted, as `-<name> <value>` in schema order.
//
// Owner: CMD (openspec/changes/m13-plugins design D3, D10).

#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/value.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/plugin/bridge/schema.hpp"

namespace hefesto::plugin::bridge {

/// "Plugin input limits": one result holds at most 1 000 000 list elements
/// and 64 MiB of text (PLUGIN-CMD-004 past either).
inline constexpr std::size_t kMaxResultElements = 1'000'000;
inline constexpr std::size_t kMaxResultBytes = std::size_t{64} << 20;

/// Counts what a result takes while it is converted from plugin memory, so
/// that a runaway result is refused before it is copied whole.
class ResultBudget {
 public:
  /// Takes one list element of `bytes` text bytes; false past a cap.
  [[nodiscard]] bool take_element(std::size_t bytes) noexcept;
  /// Takes `bytes` text bytes of a scalar result; false past the cap.
  [[nodiscard]] bool take_bytes(std::size_t bytes) noexcept;
  [[nodiscard]] std::size_t elements() const noexcept { return elements_; }
  [[nodiscard]] std::size_t bytes() const noexcept { return bytes_; }

 private:
  std::size_t elements_ = 0;
  std::size_t bytes_ = 0;
};

/// The PLUGIN-CMD-004 refusal of a result past a cap.
[[nodiscard]] hefesto::diag::Diagnostic result_too_large(std::string_view command);

/// The Tcl text of a result (Q-PLUGIN-13).
[[nodiscard]] std::string format_result(const hefesto::cmd::Value& value);

/// The Tcl text of one argument value as the log line writes it (before
/// Tcl quoting): `coord` in internal units with the `i` suffix (so the line
/// replays the same under any `units`/`snap` setting), `bool` as 1 or 0,
/// `double` as a result double.
[[nodiscard]] std::string format_arg(const ArgValue& value);

/// The canonical invocation the command log records for a call
/// (Q-PLUGIN-13): every given or defaulted argument in schema order.
/// CommandLog writes it with Tcl's quoting (cmd::format_command_line).
[[nodiscard]] hefesto::cmd::Invocation canonical_invocation(const CommandDesc& desc, const ArgList& values,
                                                   const hefesto::cmd::Invocation& typed);

/// canonical_invocation() as the one logged line.
[[nodiscard]] std::string canonical_log_line(const CommandDesc& desc, const ArgList& values);

}  // namespace hefesto::plugin::bridge
