// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Internal to digital/config: the span-keeping JSON and YAML readers and the
// writers of values in each syntax (config.hpp; Q-DIGITAL-8, -28, -62).
//
// Owner: CONFIG.

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/digital/config/config.hpp"

namespace hefesto::digital::config::detail {

/// What a reader produced: the root, or (YAML) the read-only reason.
struct ReadResult {
  ConfigNode root;
  std::optional<diag::Diagnostic> read_only;  // DIGITAL-CONFIG-028
};

/// Strict JSON (RFC 8259, UTF-8) with spans.
[[nodiscard]] diag::Outcome<ReadResult> read_json(std::string_view text, const ConfigLimits& limits);
/// The YAML subset of Q-DIGITAL-28 with spans; a construct outside it gives
/// a read-only result, malformed YAML DIGITAL-CONFIG-001.
[[nodiscard]] diag::Outcome<ReadResult> read_yaml(std::string_view text, const ConfigLimits& limits);

[[nodiscard]] diag::Diagnostic parse_error(std::size_t line, const std::string& text);
[[nodiscard]] diag::Diagnostic limit_error(const ConfigLimits& limits, const std::string& what, std::size_t value,
                                           std::size_t limit);
[[nodiscard]] diag::Diagnostic read_only_error(std::size_t line, const std::string& construct);
/// The 1-based line of byte `offset` of `text`.
[[nodiscard]] std::size_t line_of(std::string_view text, std::size_t offset) noexcept;

/// A JSON string literal of `text` (quotes included; `"`, `\` and control
/// characters escaped, other bytes as they are).
[[nodiscard]] std::string json_quote(std::string_view text);
/// `node` in JSON at nesting `indent` (spaces of the enclosing line); sourced
/// scalars and keys are copied from `source`.
[[nodiscard]] std::string render_json(const ConfigNode& node, std::string_view source, std::size_t indent);

/// How PyYAML (YAML 1.1, as LibreLane reads it) resolves a plain scalar
/// (Q-DIGITAL-62): null, boolean, number or string.
[[nodiscard]] NodeKind yaml_plain_kind(std::string_view text) noexcept;
/// A YAML scalar (plain when it reads back as the same string, otherwise
/// double-quoted); `in_flow` also quotes flow indicators.
[[nodiscard]] std::string yaml_scalar(const ConfigNode& node, std::string_view source, bool in_flow);
/// A YAML mapping key.
[[nodiscard]] std::string yaml_key(const ConfigNode& member, std::string_view source);
/// The text after `key:` (or `-`) of a member whose entries sit at column
/// `indent`: " <scalar or flow list>" or "\n" + block lines at indent + 2.
[[nodiscard]] std::string render_yaml_value(const ConfigNode& node, std::string_view source, std::size_t indent);

}  // namespace hefesto::digital::config::detail
