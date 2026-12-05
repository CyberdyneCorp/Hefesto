// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The tool catalogue as data (capability agent-mcp-server, requirements
// "Tool catalogue" and "Tool registry shared with the layout agent";
// openspec/changes/m11-agent-mcp-server design D8/D9): one spec per tool with
// its title, description, class, the commands it runs (listed only when all
// are registered, Q-AGENT-13), its annotations and its input and output JSON
// Schemas as JSON text. The schemas use only the validator subset of design
// D8; every array and string of an input schema is bounded at or below the
// Q-AGENT-23 limits. One file per class (catalogue/read.cpp, edit.cpp,
// run.cpp); the tool functions live in tools/read/, tools/edit/, tools/run/.
//
// Owner: TOOLS round 1 (design D3).

#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace hefesto::mcp::catalogue {

struct ToolSpec {
  std::string name;
  std::string title;
  std::string description;
  std::string cls;  // "read", "edit" or "run"
  std::string input_schema;   // JSON text
  std::string output_schema;  // JSON text
  std::vector<std::string> commands;
  bool destructive = false;
  bool idempotent = false;
};

[[nodiscard]] std::vector<ToolSpec> read_specs();
[[nodiscard]] std::vector<ToolSpec> edit_specs();
[[nodiscard]] std::vector<ToolSpec> run_specs();
/// The schema of one `drc listall why` group in a result ({why, areas}).
[[nodiscard]] std::string why_groups_schema();

/// The limits the schemas and tools share (Q-AGENT-23).
inline constexpr std::size_t kMaxRects = 10'000;     // rectangles per paint or erase call
inline constexpr std::size_t kMaxLabels = 1'000;     // labels per call
inline constexpr std::size_t kDefaultPage = 1'000;   // items per page by default
inline constexpr std::size_t kMaxPage = 10'000;      // items per page at most
inline constexpr std::size_t kMaxInlineNetlist = 1u << 20;  // bytes of netlist returned inline
inline constexpr std::size_t kMaxResultText = 8u << 20;     // bytes of one result text
inline constexpr std::size_t kMaxNameLength = 1'024;  // cell, instance, layer and label names
inline constexpr std::size_t kMaxPathLength = 4'096;
inline constexpr int kMaxHierarchyDepth = 32;
inline constexpr int kMaxUndoSteps = 100;

/// The longest cursor text (a 4 KiB key in base64) and printed output kept
/// in a structured result (the JSON string limit).
inline constexpr std::size_t kMaxCursorLength = 8'192;
inline constexpr std::size_t kMaxOutputText = std::size_t{1} << 20U;

/// Shared schema fragments (JSON text) in the subset the registry accepts
/// (schema/validate.hpp check_schema).
namespace schema {
/// {"type":"string","maxLength":n}.
[[nodiscard]] std::string str(std::size_t max_length);
/// An array of `items` with at most `max_items` elements.
[[nodiscard]] std::string arr(std::string_view items, std::size_t max_items);
/// An object with `properties` (JSON members text), `required` (a JSON
/// array text) and `additionalProperties: false`.
[[nodiscard]] std::string obj(std::string_view properties, std::string_view required = "[]");
/// A length: a JSON number (µm, exact decimal) or a string with a unit suffix.
[[nodiscard]] std::string length();
/// A rectangle [x1, y1, x2, y2] of lengths.
[[nodiscard]] std::string rect();
/// A point [x, y] of lengths.
[[nodiscard]] std::string point();
/// A bounded name string (cells, layers, labels, instances).
[[nodiscard]] std::string name();
/// A list of layer names (1..64).
[[nodiscard]] std::string layers();
/// A rectangle in a result: four exact micron strings.
[[nodiscard]] std::string rect_out();
/// A cursor in a result.
[[nodiscard]] std::string cursor_out();
/// The paging arguments `cursor` and `limit`, as two properties.
[[nodiscard]] std::string paging_properties();
/// An output schema object with `properties` plus the printed `output`
/// text a result may carry (the registry adds `diagnostics`).
[[nodiscard]] std::string output(std::string_view properties);
/// An input schema object (the registry adds `timeout_s`).
[[nodiscard]] std::string input(std::string_view properties, std::string_view required = "[]");
}  // namespace schema

}  // namespace hefesto::mcp::catalogue
