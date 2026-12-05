// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// What every tool of the catalogue shares (design D8-D10): registering a
// catalogue spec, running the commands of a tool's equivalent script through
// CallContext::run (origin `agent`), the Tcl result text of the last command
// (Q-AGENT-16), results with their diagnostics, coordinates in and out
// through the TOOLS decoders (Q-AGENT-15), the edit-cell and window-cell
// checks, and listing pages.
//
// Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server design D3).

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/coordinates.hpp"
#include "hefesto/cmd/value.hpp"
#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/mcp/json/json.hpp"
#include "hefesto/mcp/server/cursor.hpp"
#include "hefesto/mcp/tools/call_context.hpp"
#include "hefesto/mcp/tools/registry.hpp"
#include "hefesto/mcp/tools/tool_result.hpp"
#include "hefesto/tech/types.hpp"

namespace hefesto::db {
class CellDef;
}

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::mcp::catalogue {
struct ToolSpec;
}

namespace hefesto::mcp::support {

/// Adds `spec` with `fn` to `registry` (a malformed spec is a programming
/// error: the registry refuses it and the unit test that registers every
/// tool fails).
void add(tools::Registry& registry, const catalogue::ToolSpec& spec, tools::ToolFn fn);
/// The descriptor of `spec` (schemas parsed from their JSON text).
[[nodiscard]] tools::ToolDescriptor descriptor(const catalogue::ToolSpec& spec);

/// The session's editor (CMD-SESSION-001 when the context has none).
[[nodiscard]] diag::Outcome<editor::EditorState*> editor(tools::CallContext& ctx);

/// The commands of one call, run in order through CallContext::run.
class Runner {
 public:
  explicit Runner(tools::CallContext& ctx) : ctx_(ctx) {}

  /// Runs one command; false when it failed (also after a stop).
  bool run(std::string name, std::vector<std::string> args = {});

  /// The last command's result value as Tcl text (tcl_result_text).
  [[nodiscard]] std::string text() const;
  [[nodiscard]] const cmd::Value& value() const noexcept { return last_.value; }
  [[nodiscard]] bool failed() const noexcept { return failed_; }
  [[nodiscard]] const std::vector<diag::Diagnostic>& diagnostics() const noexcept { return diagnostics_; }

  /// The call's result: when a command failed, an error result naming its
  /// first error diagnostic (MCP-TOOL-003 when it has none) with every
  /// diagnostic; else `text`, `structured` plus `output` (the commands'
  /// printed messages, one per line, when any) and the diagnostics.
  [[nodiscard]] tools::ToolResult finish(std::string text, Json structured = Json::object()) const;
  /// finish(text()).
  [[nodiscard]] tools::ToolResult finish_with_last(Json structured = Json::object()) const;

 private:
  tools::CallContext& ctx_;
  cmd::CommandResult last_;
  std::vector<diag::Diagnostic> diagnostics_;
  bool failed_ = false;
  std::string failed_command_;
};

/// A successful result with one text block.
[[nodiscard]] tools::ToolResult result(std::string text, Json structured = Json::object(),
                                       std::vector<diag::Diagnostic> diagnostics = {});
/// An error result (isError true) naming `code` and `message`.
[[nodiscard]] tools::ToolResult error(std::string_view code, std::string message,
                                      std::vector<diag::Diagnostic> extra = {});
/// An error result from a decoder's diagnostic.
[[nodiscard]] tools::ToolResult error(diag::Diagnostic d);

/// Replaces the first text block of `r`.
void set_text(tools::ToolResult& r, std::string text);
void add_diagnostic(tools::ToolResult& r, diag::Diagnostic d);
void add_resource_link(tools::ToolResult& r, std::string uri, std::string name, std::string mime_type);

/// The coordinate units of the session.
[[nodiscard]] cmd::CoordinateUnits units(const tools::CallContext& ctx);
/// `iu` as an exact micron decimal (`<iu>i` without a micron scale).
[[nodiscard]] std::string um(std::int64_t iu, const cmd::CoordinateUnits& units);
/// A rectangle as four exact micron strings.
[[nodiscard]] Json rect_json(const db::Rect& r, const cmd::CoordinateUnits& units);
/// A command argument in internal units: `<iu>i` (design D10).
[[nodiscard]] std::string iu_arg(std::int64_t iu);
/// `box values` arguments of `r`.
[[nodiscard]] std::vector<std::string> box_args(const db::Rect& r);

/// Argument decoding through the TOOLS decoders (MCP-ARG-002/003/004).
[[nodiscard]] diag::Outcome<db::Coord> length_arg(tools::CallContext& ctx, const Json& value);
/// A rectangle; `allow_empty` accepts a zero-width or zero-height one (a
/// point or line label), which the decoder refuses.
[[nodiscard]] diag::Outcome<db::Rect> rect_arg(tools::CallContext& ctx, const Json& value, bool allow_empty = false);
[[nodiscard]] diag::Outcome<db::Point> point_arg(tools::CallContext& ctx, const Json& value);
/// One layer name, resolved as the command layer resolves it (MCP-ARG-004).
[[nodiscard]] diag::Outcome<std::string> layer_arg(tools::CallContext& ctx, const Json& value);
/// The tile types of layer names (aliases expanded).
[[nodiscard]] diag::Outcome<std::vector<tech::TileType>> layer_types(tools::CallContext& ctx, const Json& names);

/// The edit cell; when `args` has `cell`, it must name the edit cell
/// (MCP-TOOL-010 otherwise, and when there is no edit cell).
[[nodiscard]] diag::Outcome<db::CellDef*> edit_cell(tools::CallContext& ctx, const Json& args);
/// The cell `name` of the session (MCP-TOOL-010 when absent).
[[nodiscard]] diag::Outcome<db::CellDef*> find_cell(tools::CallContext& ctx, const Json& name);
/// The root cell of the current layout window; when `args` has `cell`, it
/// must name it (MCP-TOOL-010).
[[nodiscard]] diag::Outcome<db::CellDef*> window_cell(tools::CallContext& ctx, const Json& args);
/// A project-relative path for writing (MCP-ARG-001 for an absolute path
/// or one with a `..` component; the sandboxed file system checks links).
[[nodiscard]] diag::Status relative_path(std::string_view path);

/// One page of a listing: the items after `offset`, at most `limit`.
struct Page {
  std::size_t offset = 0;
  std::size_t limit = 0;
};
/// `cursor` (of the listing `kind`, made by next_cursor) and `limit` of `args`.
[[nodiscard]] diag::Outcome<Page> page_arg(tools::CallContext& ctx, const Json& args, CursorKind kind);
/// The cursor of the page that starts after `next` items, or nullopt when
/// all `total` items were listed.
[[nodiscard]] std::optional<std::string> next_cursor(CursorKind kind, std::size_t next, std::size_t total);

/// One page of `drc listall why`'s value (pairs of why-text and area
/// list): the Tcl pairs of the page, their JSON form and the number of
/// groups in all.
struct WhyPage {
  cmd::Value::List tcl;
  Json errors = Json::array();
  std::size_t groups = 0;
};
/// The why-text groups of `value` from `page.offset`, at most `page.limit`.
[[nodiscard]] WhyPage why_page(const cmd::Value& value, const Page& page);
/// The structured result of a why page: {"errors":[...]} plus `nextCursor`
/// (kind drc) when groups follow; members of `extra` come first.
[[nodiscard]] Json why_page_json(WhyPage& why, const Page& page, Json extra = Json::object());

/// The string member `key` of `args`, or `fallback`.
[[nodiscard]] std::string string_arg(const Json& args, std::string_view key, std::string fallback = {});
/// The integer member `key` of `args`, or `fallback`.
[[nodiscard]] std::int64_t int_arg(const Json& args, std::string_view key, std::int64_t fallback);

/// A Tcl list of `items` (cmd::Value's list form).
[[nodiscard]] std::string tcl_list(const std::vector<std::string>& items);
/// The elements of a list value as their string forms; a scalar is one element.
[[nodiscard]] std::vector<std::string> value_strings(const cmd::Value& value);

}  // namespace hefesto::mcp::support
