// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Shared JSON Schema fragments of the tool catalogue, in the subset the
// registry accepts (design D8; schema/validate.hpp check_schema): objects
// with `additionalProperties: false`, arrays with `maxItems`, strings with
// `maxLength`, the fixed unit pattern only. The registry adds `timeout_s` to
// every input schema and `diagnostics` to every output schema.
// Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server design D3).

#include <string>
#include <string_view>

#include "hefesto/mcp/json/json.hpp"
#include "hefesto/mcp/schema/validate.hpp"
#include "hefesto/mcp/tools/catalogue/catalogue.hpp"

namespace hefesto::mcp::catalogue::schema {

std::string str(std::size_t max_length) {
  return R"({"type":"string","maxLength":)" + std::to_string(max_length) + "}";
}

std::string arr(std::string_view items, std::size_t max_items) {
  return R"({"type":"array","maxItems":)" + std::to_string(max_items) + R"(,"items":)" + std::string{items} + "}";
}

std::string obj(std::string_view properties, std::string_view required) {
  return R"({"type":"object","properties":{)" + std::string{properties} + R"(},"required":)" + std::string{required} +
         R"(,"additionalProperties":false})";
}

std::string length() {
  return R"({"oneOf":[{"type":"number"},{"type":"string","maxLength":64,"pattern":)" +
         write_json(Json(std::string{mcp::schema::kUnitPattern})) + "}]}";
}

std::string rect() {
  return R"({"type":"array","minItems":4,"maxItems":4,"items":)" + length() + "}";
}

std::string point() {
  return R"({"type":"array","minItems":2,"maxItems":2,"items":)" + length() + "}";
}

std::string name() {
  return str(kMaxNameLength);
}

std::string layers() {
  return R"({"type":"array","minItems":1,"maxItems":64,"items":)" + name() + "}";
}

std::string rect_out() {
  return arr(str(32), 4);
}

std::string cursor_out() {
  return str(kMaxCursorLength);
}

std::string paging_properties() {
  return R"("cursor":)" + str(kMaxCursorLength) + R"(,"limit":{"type":"integer","minimum":1,"maximum":)" +
         std::to_string(kMaxPage) + "}";
}

std::string output(std::string_view properties) {
  std::string members{properties};
  if (!members.empty()) {
    members += ',';
  }
  members += R"("output":)" + str(kMaxOutputText);
  return obj(members);
}

std::string input(std::string_view properties, std::string_view required) {
  return obj(properties, required);
}

}  // namespace hefesto::mcp::catalogue::schema
