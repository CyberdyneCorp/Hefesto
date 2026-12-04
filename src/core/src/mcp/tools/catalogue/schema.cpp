// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Shared JSON Schema fragments of the tool catalogue (design D8 subset).
// Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server design D3).

#include <string>
#include <string_view>

#include "hefesto/mcp/tools/catalogue/catalogue.hpp"

namespace hefesto::mcp::catalogue::schema {

std::string length() {
  return R"({"oneOf":[{"type":"number"},)"
         R"({"type":"string","maxLength":64,"pattern":"^-?[0-9]+(\\.[0-9]+)?(i|l|g|um|nm|mm|cm)$"}]})";
}

std::string rect() {
  return R"({"type":"array","minItems":4,"maxItems":4,"items":)" + length() + "}";
}

std::string point() {
  return R"({"type":"array","minItems":2,"maxItems":2,"items":)" + length() + "}";
}

std::string name() {
  return R"({"type":"string","maxLength":)" + std::to_string(kMaxNameLength) + "}";
}

std::string layers() {
  return R"({"type":"array","minItems":1,"maxItems":64,"items":)" + name() + "}";
}

std::string paging_properties() {
  return R"("cursor":{"type":"string","maxLength":1024},)"
         R"("limit":{"type":"integer","minimum":1,"maximum":)" +
         std::to_string(kMaxPage) + "}";
}

std::string output(std::string_view properties) {
  std::string text = R"({"type":"object","properties":{)";
  text += properties;
  if (!properties.empty()) {
    text += ',';
  }
  text += R"("output":{"type":"string"}}})";
  return text;
}

std::string input(std::string_view properties, std::string_view required) {
  std::string text = R"({"type":"object","properties":{)";
  text += properties;
  text += R"(},"required":)";
  text += required;
  text += R"(,"additionalProperties":false})";
  return text;
}

}  // namespace hefesto::mcp::catalogue::schema
