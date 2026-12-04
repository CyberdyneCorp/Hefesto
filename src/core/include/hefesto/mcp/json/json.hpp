// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// JSON reading under limits and JSON writing on one line for the MCP server
// (capability agent-mcp-server "Headless stdio server" framing, "MCP input
// limits"; design D6, Q-AGENT-15, Q-AGENT-23).
//
// The value type is nlohmann's ordered_json (members keep the order they
// were read or inserted in, so output never depends on hashing). One
// difference from plain nlohmann values: a number read from a message that
// is not an integer (`0.46`, `1e3`, an integer too large for 64 bits) is
// kept as its source text, never converted to a double, so that a micron
// value is read exactly (Q-AGENT-15). Such a number is stored as a binary
// value with subtype kNumberTextSubtype; use the helpers below (is_number,
// number_text, number_as_double) rather than Json::is_number() on values
// that came from a client. Integers stay ordinary integers. Values the
// server builds may use ordinary doubles; write_json_line prints both.
//
// Owner: PROTO (m11-agent-mcp-server design D3).

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/mcp/limits.hpp"

namespace hefesto::mcp {

using Json = nlohmann::ordered_json;

/// The binary subtype that marks a number kept as its source text.
inline constexpr std::uint8_t kNumberTextSubtype = 0x4E;  // 'N'

/// Reads one JSON value from `text` (one message, without its newline)
/// with nlohmann's SAX interface, enforcing `limits` while it reads: the
/// message size (MCP-LIMIT-001), the nesting depth (MCP-LIMIT-002), string
/// and key length, array elements and object members (MCP-LIMIT-003).
/// Malformed JSON and ill-formed UTF-8 fail with MCP-PROTO-001; a duplicate
/// key in one object fails with MCP-PROTO-002, so a validator and a tool
/// can never see different values. Reading stops at the first limit.
[[nodiscard]] diag::Outcome<Json> parse_json(std::string_view text, const JsonLimits& limits = {});

/// `value` as compact JSON on one line ending with '\n': control
/// characters, U+2028 and U+2029 are escaped, so no output contains a raw
/// line break; non-ASCII text is kept as UTF-8 (ill-formed bytes are
/// replaced by U+FFFD). Numbers kept as text are written as that text.
[[nodiscard]] std::string write_json_line(const Json& value);

/// write_json_line() without the trailing '\n'.
[[nodiscard]] std::string write_json(const Json& value);

/// A number kept as its source text. `text` must follow the JSON number
/// grammar (RFC 8259 section 6); otherwise a null value is returned.
[[nodiscard]] Json number_from_text(std::string_view text);

/// True for every JSON number: integer, unsigned, double, or kept as text.
[[nodiscard]] bool is_number(const Json& value) noexcept;

/// True for a number whose value is a whole number (JSON Schema `integer`):
/// an integer, or a number kept as text such as `5.0` or `1e2`.
[[nodiscard]] bool is_integral_number(const Json& value);

/// The exact decimal text of a number: the source text when it was kept,
/// the decimal digits of an integer, or the shortest round-trip text of a
/// double built by the server. nullopt when `value` is not a number.
[[nodiscard]] std::optional<std::string> number_text(const Json& value);

/// The number's nearest double, for uses that are not coordinates (time
/// limits, sizes); nullopt when `value` is not a number.
[[nodiscard]] std::optional<double> number_as_double(const Json& value);

/// The number as a 64-bit integer when it is a whole number in range;
/// nullopt otherwise.
[[nodiscard]] std::optional<std::int64_t> number_as_int64(const Json& value);

}  // namespace hefesto::mcp
