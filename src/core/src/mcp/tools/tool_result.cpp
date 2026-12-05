// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Tool results as MCP CallToolResult (design D8, Q-AGENT-16, Q-AGENT-17).
//
// Owner: TOOLS root (m11-agent-mcp-server design D3).

#include "hefesto/mcp/tools/tool_result.hpp"

#include <utility>
#include <variant>

#include "hefesto/mcp/server/cursor.hpp"

namespace hefesto::mcp::tools {

namespace {

Json content_json(const Content& c) {
  Json out = Json::object();
  switch (c.kind) {
    case Content::Kind::text:
      out["type"] = "text";
      out["text"] = c.text;
      break;
    case Content::Kind::image:
      out["type"] = "image";
      out["data"] = base64_encode(c.data);
      out["mimeType"] = c.mime_type;
      break;
    case Content::Kind::resource_link:
      out["type"] = "resource_link";
      out["uri"] = c.uri;
      out["name"] = c.name;
      out["mimeType"] = c.mime_type;
      break;
  }
  return out;
}

Json location_json(const diag::Location& location) {
  if (const auto* source = std::get_if<diag::SourceLocation>(&location)) {
    Json out = Json::object();
    out["file"] = source->file;
    out["line"] = source->line;
    return out;
  }
  if (const auto* layout = std::get_if<diag::LayoutLocation>(&location)) {
    Json out = Json::object();
    out["cell"] = layout->cell;
    out["x"] = layout->x;
    out["y"] = layout->y;
    return out;
  }
  return nullptr;
}

}  // namespace

Content Content::make_text(std::string text) {
  Content c;
  c.text = std::move(text);
  return c;
}

Content Content::make_image(std::string png_bytes, std::string mime_type) {
  Content c;
  c.kind = Kind::image;
  c.data = std::move(png_bytes);
  c.mime_type = std::move(mime_type);
  return c;
}

Content Content::make_link(std::string uri, std::string name, std::string mime_type) {
  Content c;
  c.kind = Kind::resource_link;
  c.uri = std::move(uri);
  c.name = std::move(name);
  c.mime_type = std::move(mime_type);
  return c;
}

ToolResult ToolResult::ok(std::string text, Json structured) {
  ToolResult r;
  r.content.push_back(Content::make_text(std::move(text)));
  r.structured = std::move(structured);
  return r;
}

ToolResult ToolResult::error(diag::Diagnostic error, std::vector<diag::Diagnostic> more) {
  ToolResult r;
  r.is_error = true;
  r.content.push_back(Content::make_text(error.code + ": " + error.text));
  r.diagnostics.push_back(std::move(error));
  for (diag::Diagnostic& d : more) {
    r.diagnostics.push_back(std::move(d));
  }
  return r;
}

Json diagnostic_json(const diag::Diagnostic& diagnostic) {
  Json out = Json::object();
  out["code"] = diagnostic.code;
  out["severity"] = std::string{diag::severity_name(diagnostic.severity)};
  out["message"] = diagnostic.text;
  if (Json location = location_json(diagnostic.location); !location.is_null()) {
    out["location"] = std::move(location);
  }
  return out;
}

Json to_json(const ToolResult& result) {
  Json content = Json::array();
  for (const Content& c : result.content) {
    content.push_back(content_json(c));
  }
  Json structured = result.structured.is_object() ? result.structured : Json::object();
  Json diagnostics = Json::array();
  for (const diag::Diagnostic& d : result.diagnostics) {
    diagnostics.push_back(diagnostic_json(d));
  }
  structured["diagnostics"] = std::move(diagnostics);
  Json out = Json::object();
  out["content"] = std::move(content);
  out["structuredContent"] = std::move(structured);
  out["isError"] = result.is_error;
  return out;
}

}  // namespace hefesto::mcp::tools
