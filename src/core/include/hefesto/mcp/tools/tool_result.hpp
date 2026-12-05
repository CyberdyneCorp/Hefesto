// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// A tool call's result (capability agent-mcp-server "Tool results equal
// script results", "Errors and diagnostic codes"; design D4, D8,
// Q-AGENT-16, Q-AGENT-17): content blocks (text first: the Tcl result of
// the equivalent script, then images, then resource links), structured
// content per the output schema, the diagnostics of the commands, the error
// flag and the cells the call changed (for provenance and the audit log).
//
// Owner: TOOLS root (m11-agent-mcp-server design D3).

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/mcp/json/json.hpp"

namespace hefesto::mcp::tools {

struct Content {
  enum class Kind : std::uint8_t { text, image, resource_link };
  Kind kind = Kind::text;
  std::string text;       // text
  std::string data;       // image: the raw PNG bytes (base64-encoded on output)
  std::string mime_type;  // image, resource_link
  std::string uri;        // resource_link
  std::string name;       // resource_link

  [[nodiscard]] static Content make_text(std::string text);
  [[nodiscard]] static Content make_image(std::string png_bytes, std::string mime_type = "image/png");
  [[nodiscard]] static Content make_link(std::string uri, std::string name, std::string mime_type);
};

struct ToolResult {
  std::vector<Content> content;
  Json structured = Json::object();  // structuredContent, without `diagnostics`
  bool is_error = false;
  std::vector<diag::Diagnostic> diagnostics;
  std::vector<std::string> cells_changed;
  /// The resource that holds the whole result (e.g. hefesto://drc/<cell>);
  /// cap_result() links it when it cuts the result. Not sent itself.
  std::string rest_uri;

  /// A successful result whose first block is `text`.
  [[nodiscard]] static ToolResult ok(std::string text, Json structured = Json::object());
  /// An error result: the first text block reads "<code>: <message>" of
  /// `error`, which comes first in `diagnostics`, followed by `more`.
  [[nodiscard]] static ToolResult error(diag::Diagnostic error, std::vector<diag::Diagnostic> more = {});
};

/// A diagnostic as {"code","severity","message"} plus "location" when it
/// has one ({"file","line"} or {"cell","x","y"} in internal units).
[[nodiscard]] Json diagnostic_json(const diag::Diagnostic& diagnostic);

/// The longest prefix of `text` of at most `max` bytes that does not end
/// inside a UTF-8 sequence.
[[nodiscard]] std::size_t utf8_prefix(std::string_view text, std::size_t max) noexcept;

/// Holds `result` to `max` bytes (Q-AGENT-23 "Text of one result", 8 MiB):
/// text blocks longer in total are cut at a UTF-8 boundary, structured
/// content whose JSON text is longer is left out (no output schema requires
/// a member), and each cut adds an MCP-LIMIT-008 warning; the result then
/// ends with a resource link to `rest_uri` when it has one. True when it
/// cut something.
bool cap_result(ToolResult& result, std::size_t max);

/// The MCP CallToolResult: {"content":[...],"structuredContent":{...,
/// "diagnostics":[...]},"isError":bool}.
[[nodiscard]] Json to_json(const ToolResult& result);

}  // namespace hefesto::mcp::tools
