// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The JSON Schema subset of the tool schemas (capability agent-mcp-server
// "Tool registry shared with the layout agent", "MCP input limits"; design
// D8): `type` (object, array, string, number, integer, boolean),
// `properties`, `required`, `additionalProperties` (always false on
// objects), `items`, `enum`, `minimum`, `maximum`, `minItems`, `maxItems`,
// `maxLength`, `pattern` (only the fixed patterns below), `oneOf` (a number
// or a unit string), plus the annotation keywords `title`, `description`
// and `default`, which do not constrain. Every array and string schema
// carries `maxItems` / `maxLength`, so validation bounds allocation.
//
// Owner: TOOLS root (m11-agent-mcp-server design D3).

#pragma once

#include <string_view>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/mcp/json/json.hpp"

namespace hefesto::mcp::schema {

/// The fixed patterns `pattern` may name (compiled in, no regex engine):
inline constexpr std::string_view kLayerPattern = "^[A-Za-z0-9_.$*+-]+$";     // a layer name or alias
inline constexpr std::string_view kCellPattern = "^[^\\s/\\\\]+$";            // a cell name
inline constexpr std::string_view kUnitPattern =
    "^[-+]?([0-9]+(\\.[0-9]*)?|\\.[0-9]+)([eE][-+]?[0-9]+)?(i|l|g|um|nm|mm|cm)$";  // a length with a unit

/// Checks `value` against `schema`; the first mismatch is MCP-TOOL-002
/// with a JSON pointer to the value and the keyword that failed.
[[nodiscard]] diag::Status validate(const Json& schema, const Json& value);

/// Checks that `schema` uses only the subset: known keywords, objects with
/// `additionalProperties: false`, arrays with `maxItems`, strings with
/// `maxLength` (at or below the Q-AGENT-23 limits), fixed patterns only.
/// MCP-TOOL-002 names the schema location.
[[nodiscard]] diag::Status check_schema(const Json& schema);

}  // namespace hefesto::mcp::schema
