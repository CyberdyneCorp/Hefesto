// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Tool results as MCP CallToolResult (design D8, Q-AGENT-16, Q-AGENT-17).
//
// Owner: TOOLS root (m11-agent-mcp-server design D3).

#include "hefesto/mcp/tools/tool_result.hpp"

#include <utility>
#include <variant>

#include "hefesto/mcp/codes.hpp"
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

diag::Diagnostic cut_note(std::string text) {
  diag::Diagnostic note = diag::make(codes::kResultCut, std::move(text));
  note.severity = diag::Severity::warning;
  return note;
}

// Cuts the text blocks of `result` to `max` bytes in total; true when cut.
bool cap_text(ToolResult& result, std::size_t max) {
  std::size_t left = max;
  bool cut = false;
  for (Content& c : result.content) {
    if (c.kind != Content::Kind::text) {
      continue;
    }
    if (c.text.size() > left) {
      c.text.resize(utf8_prefix(c.text, left));
      cut = true;
    }
    left -= c.text.size();
  }
  return cut;
}

}  // namespace

std::size_t utf8_prefix(std::string_view text, std::size_t max) noexcept {
  if (text.size() <= max) {
    return text.size();
  }
  std::size_t end = max;
  // Back off over continuation bytes (10xxxxxx) to the start of the
  // sequence the cut falls in, which is then left out whole.
  while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0U) == 0x80U) {
    --end;
  }
  return end;
}

bool cap_result(ToolResult& result, std::size_t max) {
  const bool text_cut = cap_text(result, max);
  const bool structured_cut = result.structured.is_object() && !result.structured.empty() &&
                              write_json(result.structured).size() > max;
  if (structured_cut) {
    result.structured = Json::object();
  }
  if (!text_cut && !structured_cut) {
    return false;
  }
  const std::string limit = std::to_string(max) + " bytes";
  const std::string rest = result.rest_uri.empty() ? std::string{"; page it with cursor and limit"}
                                                   : "; the whole result is " + result.rest_uri;
  if (text_cut) {
    result.diagnostics.push_back(cut_note("The text of the result was cut at " + limit + rest + "."));
  }
  if (structured_cut) {
    result.diagnostics.push_back(
        cut_note("The structured content of the result is longer than " + limit + " and was left out" + rest + "."));
  }
  if (!result.rest_uri.empty()) {
    result.content.push_back(Content::make_link(result.rest_uri, "rest of the result", "application/json"));
  }
  return true;
}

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
