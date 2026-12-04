// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// JSON reading under limits and one-line writing (m11-agent-mcp-server
// tasks.md 3.1; design D6, Q-AGENT-15, Q-AGENT-23).

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/json/json.hpp"

using namespace hefesto;
using mcp::Json;

namespace {

std::string nested_arrays(std::size_t depth) {
  return std::string(depth, '[') + std::string(depth, ']');
}

}  // namespace

TEST_CASE("Deep nesting is refused while parsing", "[cap:agent-mcp-server][req:MCP input limits]") {
  CHECK(mcp::parse_json(nested_arrays(64)).ok());
  const auto deep = mcp::parse_json(nested_arrays(100));
  REQUIRE_FALSE(deep.ok());
  CHECK(deep.error().code == mcp::codes::kTooDeep);
  // The scenario's message: a tools/call whose arguments nest 100 arrays.
  const std::string call = R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"paint","arguments":{"x":)" +
                           nested_arrays(100) + "}}}";
  const auto refused = mcp::parse_json(call);
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == mcp::codes::kTooDeep);
}

TEST_CASE("String, array and member limits", "[cap:agent-mcp-server][req:MCP input limits]") {
  mcp::JsonLimits limits;
  limits.max_string = 8;
  limits.max_array = 3;
  limits.max_members = 2;
  CHECK(mcp::parse_json(R"("12345678")", limits).ok());
  CHECK(mcp::parse_json(R"("123456789")", limits).error().code == mcp::codes::kTooLarge);
  CHECK(mcp::parse_json(R"({"123456789":1})", limits).error().code == mcp::codes::kTooLarge);
  CHECK(mcp::parse_json("[1,2,3]", limits).ok());
  CHECK(mcp::parse_json("[1,2,3,4]", limits).error().code == mcp::codes::kTooLarge);
  CHECK(mcp::parse_json("[[],[],[],[]]", limits).error().code == mcp::codes::kTooLarge);
  CHECK(mcp::parse_json(R"({"a":1,"b":2})", limits).ok());
  CHECK(mcp::parse_json(R"({"a":1,"b":2,"c":3})", limits).error().code == mcp::codes::kTooLarge);
  limits.max_message = 4;
  CHECK(mcp::parse_json("12345", limits).error().code == mcp::codes::kMessageTooLong);
}

TEST_CASE("Default limits are the approved values", "[cap:agent-mcp-server][req:MCP input limits]") {
  const mcp::JsonLimits limits;
  CHECK(limits.max_message == 4U * 1024U * 1024U);
  CHECK(limits.max_depth == 64U);
  CHECK(limits.max_string == 1024U * 1024U);
  CHECK(limits.max_array == 100'000U);
  CHECK(limits.max_members == 10'000U);
  const std::string big = "\"" + std::string(1024U * 1024U + 1U, 'x') + "\"";
  CHECK(mcp::parse_json(big).error().code == mcp::codes::kTooLarge);
}

TEST_CASE("Duplicate keys and malformed JSON", "[cap:agent-mcp-server][req:Errors and diagnostic codes]") {
  const auto duplicate = mcp::parse_json(R"({"a":1,"b":{"c":1,"c":2}})");
  REQUIRE_FALSE(duplicate.ok());
  CHECK(duplicate.error().code == mcp::codes::kInvalidRequest);
  CHECK(mcp::parse_json(R"({"a":1,"a":1})").error().code == mcp::codes::kInvalidRequest);
  CHECK(mcp::parse_json(R"({"a":1})").ok());
  for (const char* bad : {"", "{", "[1,]", "{\"a\" 1}", "nul", "01", "\"\xff\"", "1 2", "{\"a\":1}x"}) {
    INFO(bad);
    const auto parsed = mcp::parse_json(bad);
    REQUIRE_FALSE(parsed.ok());
    CHECK(parsed.error().code == mcp::codes::kParseError);
  }
}

TEST_CASE("Numbers keep their source text", "[cap:agent-mcp-server][req:Argument units and coordinates]") {
  const auto parsed = mcp::parse_json(R"([0.46, 0.1, 1e3, -0.0012, 12345678901234567890123, 7, -3])");
  REQUIRE(parsed.ok());
  const Json& a = parsed.value();
  CHECK(mcp::number_text(a[0]) == "0.46");
  CHECK(mcp::number_text(a[1]) == "0.1");
  CHECK(mcp::number_text(a[2]) == "1e3");
  CHECK(mcp::number_text(a[3]) == "-0.0012");
  CHECK(mcp::number_text(a[4]) == "12345678901234567890123");
  CHECK(a[5].is_number_integer());
  CHECK(mcp::number_text(a[5]) == "7");
  CHECK(mcp::number_text(a[6]) == "-3");
  for (const Json& n : a) {
    CHECK(mcp::is_number(n));
  }
  CHECK(mcp::is_integral_number(a[2]));
  CHECK_FALSE(mcp::is_integral_number(a[0]));
  CHECK(mcp::number_as_int64(a[2]) == 1000);
  CHECK_FALSE(mcp::number_as_int64(a[4]).has_value());
  CHECK(mcp::number_as_double(a[0]) == 0.46);
  CHECK_FALSE(mcp::is_number(Json("1")));
  CHECK(mcp::number_from_text("1.").is_null());
}

TEST_CASE("Round trip and one line", "[cap:agent-mcp-server][req:Headless stdio server]") {
  const std::string text =
      R"({"a":[1,-2,0.25,1e-7,true,false,null],"b":{"c":"x\ny\r\tz\u0001  é\"\\"},"d":12345678901234567890123})";
  const auto parsed = mcp::parse_json(text);
  REQUIRE(parsed.ok());
  const std::string line = mcp::write_json_line(parsed.value());
  CHECK(line.back() == '\n');
  CHECK(line.find('\n') == line.size() - 1);
  CHECK(line.find('\r') == std::string::npos);
  CHECK(line.find("\xE2\x80\xA8") == std::string::npos);
  CHECK(line.find("\\u2028") != std::string::npos);
  CHECK(line.find("\\u2029") != std::string::npos);
  CHECK(line.find("\xC3\xA9") != std::string::npos);  // é kept as UTF-8
  const auto again = mcp::parse_json(std::string_view{line}.substr(0, line.size() - 1));
  REQUIRE(again.ok());
  CHECK(mcp::write_json(again.value()) == mcp::write_json(parsed.value()));
  CHECK(mcp::write_json(parsed.value()["d"]) == "12345678901234567890123");
}

TEST_CASE("Built values write as compact JSON", "[cap:agent-mcp-server][req:Headless stdio server]") {
  Json v = Json::object();
  v["z"] = 1;
  v["a"] = 2.5;
  v["m"] = 1.0;
  v["bad"] = "\xff";
  CHECK(mcp::write_json(v) == "{\"z\":1,\"a\":2.5,\"m\":1.0,\"bad\":\"\xEF\xBF\xBD\"}");
}
