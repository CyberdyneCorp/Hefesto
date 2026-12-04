// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The JSON Schema subset (m11-agent-mcp-server tasks.md 4.2; design D8).

#include <catch2/catch_test_macros.hpp>

#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/schema/validate.hpp"
#include "server/server_fixture.hpp"

using namespace hefesto;
using namespace hefesto::mcp;

namespace {

#define SCHEMA_TAGS "[cap:agent-mcp-server][req:Tool registry shared with the layout agent]"

// The input schema of a paint-like tool: a layer, up to 3 rectangles of
// numbers or unit strings, a mode.
Json paint_schema() {
  return test::parse(R"({
    "type": "object",
    "properties": {
      "cell": {"type": "string", "maxLength": 64, "pattern": "^[^\\s/\\\\]+$"},
      "layer": {"type": "string", "maxLength": 32, "pattern": "^[A-Za-z0-9_.$*+-]+$"},
      "rects": {"type": "array", "maxItems": 3, "minItems": 1, "items": {
        "type": "array", "minItems": 4, "maxItems": 4, "items": {"oneOf": [
          {"type": "number", "minimum": -1000000, "maximum": 1000000},
          {"type": "string", "maxLength": 32,
           "pattern": "^[-+]?([0-9]+(\\.[0-9]*)?|\\.[0-9]+)([eE][-+]?[0-9]+)?(i|l|g|um|nm|mm|cm)$"}]}}},
      "mode": {"type": "string", "enum": ["area", "cell", "clear"]},
      "steps": {"type": "integer", "minimum": 1, "maximum": 100},
      "overwrite": {"type": "boolean", "description": "replace an existing file", "default": false}
    },
    "required": ["layer"],
    "additionalProperties": false
  })");
}

std::string code_of(const diag::Status& s) {
  return s.ok() ? std::string{} : s.error().code;
}

}  // namespace

TEST_CASE("Valid arguments pass the subset", SCHEMA_TAGS) {
  const Json schema = paint_schema();
  REQUIRE(schema::check_schema(schema).ok());
  CHECK(schema::validate(schema, test::parse(R"({"layer":"metal1"})")).ok());
  CHECK(schema::validate(schema, test::parse(R"({"cell":"inv_1","layer":"m1","rects":[[0,0,2,0.5],["0um",".5um","1e3nm","4i"]],"mode":"cell","steps":5.0,"overwrite":true})"))
            .ok());
}

TEST_CASE("Schema mismatch is MCP-TOOL-002", "[cap:agent-mcp-server][req:Errors and diagnostic codes]") {
  const Json schema = paint_schema();
  for (const char* bad : {R"({"layer":5})", R"({})", R"({"layer":"m1","extra":1})", R"({"layer":"a b"})",
                          R"({"layer":"m1","cell":"a/b"})", R"({"layer":"m1","rects":[]})",
                          R"({"layer":"m1","rects":[[0,0,1]]})", R"({"layer":"m1","rects":[[0,0,1,"1xx"]]})",
                          R"({"layer":"m1","rects":[[0,0,1,2000000]]})", R"({"layer":"m1","mode":"all"})",
                          R"({"layer":"m1","steps":0})", R"({"layer":"m1","steps":1.5})",
                          R"({"layer":"m1","overwrite":"yes"})", R"([1])",
                          R"({"layer":"m1","rects":[[0,0,1,1],[0,0,1,1],[0,0,1,1],[0,0,1,1]]})"}) {
    INFO(bad);
    CHECK(code_of(schema::validate(schema, test::parse(bad))) == codes::kSchemaMismatch);
  }
  const auto status = schema::validate(schema, test::parse(R"({"layer":"m1","rects":[[0,0,1,"x"]]})"));
  REQUIRE_FALSE(status.ok());
  CHECK(status.error().text.find("/rects/0/3") != std::string::npos);
}

TEST_CASE("String length counts characters", SCHEMA_TAGS) {
  const Json schema = test::parse(R"({"type":"string","maxLength":2})");
  CHECK(schema::validate(schema, Json("\xC3\xA9\xC3\xA9")).ok());  // two characters, four bytes
  CHECK_FALSE(schema::validate(schema, Json("abc")).ok());
}

TEST_CASE("The self-check accepts only the subset", "[cap:agent-mcp-server][req:MCP input limits]") {
  for (const char* bad :
       {R"({"type":"object","properties":{}})", R"({"type":"array","items":{"type":"number"}})",
        R"({"type":"array","maxItems":100001,"items":{"type":"number"}})", R"({"type":"array","maxItems":3})",
        R"({"type":"string"})", R"({"type":"string","maxLength":1048577})",
        R"({"type":"string","maxLength":3,"pattern":"^.*$"})", R"({"type":"null"})", R"({"type":["string","number"]})",
        R"({"type":"number","format":"x"})", R"({"anyOf":[{"type":"number"}]})", R"({})", R"(5)",
        R"({"type":"object","properties":{"a":{"type":"number"}},"required":["b"],"additionalProperties":false})",
        R"({"oneOf":[]})"}) {
    INFO(bad);
    CHECK(code_of(schema::check_schema(test::parse(bad))) == codes::kSchemaMismatch);
  }
  for (const char* good : {R"({"type":"string","enum":["a","b"]})", R"({"enum":[1,2]})",
                           R"({"oneOf":[{"type":"number"},{"type":"boolean"}]})",
                           R"({"type":"object","properties":{},"additionalProperties":false})"}) {
    INFO(good);
    CHECK(schema::check_schema(test::parse(good)).ok());
  }
}
