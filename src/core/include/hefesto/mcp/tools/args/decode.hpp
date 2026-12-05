// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Decoding of tool arguments (capability agent-mcp-server "Argument units
// and coordinates", "MCP input limits"; design D10, Q-AGENT-15).
//
// Lengths and coordinates are microns. A JSON number is read from its
// source text as an exact decimal and converted with the technology's
// output scale as an exact rational (internal = µm * 100 * e / s for the
// CIF output style's scale factor s and expander e, the rule `um` follows
// in cmd::parse_distance); a value that does not fall on the internal grid
// is refused with MCP-ARG-002, never rounded. A JSON string is a number
// with a unit suffix (`i`, `l`, `g`, `um`, `nm`, `mm`, `cm`) read by
// cmd::parse_distance with the rules of a typed command. Values outside the
// database's coordinate range are MCP-ARG-003. Structured results give a
// coordinate as {"um": "<exact decimal>", "iu": <integer>}.
//
// Owner: TOOLS root (m11-agent-mcp-server design D3).

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/cmd/coordinates.hpp"
#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/mcp/json/json.hpp"
#include "hefesto/mcp/limits.hpp"
#include "hefesto/mcp/server/cursor.hpp"

namespace hefesto::db {
class CellLibrary;
}
namespace hefesto::tech {
class Technology;
}

namespace hefesto::mcp::tools {

/// One length or coordinate along `axis`. `relative`: a size or offset (no
/// grid origin for `g` units).
[[nodiscard]] diag::Outcome<db::Coord> decode_length(const Json& value, const cmd::CoordinateUnits& units,
                                                     cmd::Axis axis = cmd::Axis::x, bool relative = true);

/// [x, y] as an absolute point.
[[nodiscard]] diag::Outcome<db::Point> decode_point(const Json& value, const cmd::CoordinateUnits& units);

/// [x1, y1, x2, y2] in any corner order, normalized to lower-left and
/// upper-right; an empty rectangle is MCP-ARG-002.
[[nodiscard]] diag::Outcome<db::Rect> decode_rect(const Json& value, const cmd::CoordinateUnits& units);

/// Layer names as the command layer resolves them (unique prefix, aliases;
/// a multi-type alias is accepted): a string or an array of strings. An
/// unknown or ambiguous name is MCP-ARG-004. The names are returned as
/// given, for the commands' own type-list argument.
[[nodiscard]] diag::Outcome<std::vector<std::string>> decode_layers(const Json& value,
                                                                   const tech::Technology& technology);

/// A cell name: a non-empty string of at most 1,024 bytes without white
/// space or control characters (MCP-ARG-002). With `library`, the cell
/// must exist (MCP-TOOL-010).
[[nodiscard]] diag::Outcome<std::string> decode_cell(const Json& value, const db::CellLibrary* library = nullptr);

/// The page size: absent or null gives limits.default_page; otherwise an
/// integer in [1, limits.max_page] (MCP-ARG-003).
[[nodiscard]] diag::Outcome<std::size_t> decode_limit(const Json& value, const Limits& limits = {});

/// An optional cursor of the listing `kind` (MCP-PROTO-004 when invalid).
[[nodiscard]] diag::Outcome<std::optional<Cursor>> decode_cursor(const Json& value, CursorKind kind);

/// `internal` internal units as an exact decimal number of microns ("0.46",
/// "-1.005", "3"); the lambda-free form needs the output scale, without
/// which the text is "<internal>i".
[[nodiscard]] std::string format_microns(db::Coord internal, const cmd::CoordinateUnits& units);

/// {"um": format_microns(internal), "iu": internal}.
[[nodiscard]] Json coordinate_json(db::Coord internal, const cmd::CoordinateUnits& units);

}  // namespace hefesto::mcp::tools
