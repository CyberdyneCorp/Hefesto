// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Framing and the JSON-RPC message model (m11-agent-mcp-server tasks.md
// 3.2, 3.3; design D6, Q-AGENT-8, Q-AGENT-17, Q-AGENT-23).

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <variant>

#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/json/json.hpp"
#include "hefesto/mcp/rpc/line_splitter.hpp"
#include "hefesto/mcp/rpc/message.hpp"

using namespace hefesto;
using mcp::Json;
using mcp::rpc::LineSplitter;
using mcp::rpc::SplitEvent;

namespace {

Json parse(std::string_view text) {
  auto parsed = mcp::parse_json(text);
  REQUIRE(parsed.ok());
  return parsed.value();
}

}  // namespace

TEST_CASE("Line splitting", "[cap:agent-mcp-server][req:Headless stdio server]") {
  LineSplitter splitter;
  splitter.feed("{\"a\":1}\r\n{\"b\"");
  splitter.feed(":2}\n\n");
  auto first = splitter.next_line();
  REQUIRE(first);
  CHECK(first->kind == SplitEvent::Kind::line);
  CHECK(first->text == "{\"a\":1}");
  auto second = splitter.next_line();
  REQUIRE(second);
  CHECK(second->text == "{\"b\":2}");
  auto empty = splitter.next_line();
  REQUIRE(empty);
  CHECK(empty->text.empty());
  CHECK_FALSE(splitter.next_line());
  splitter.feed("tail");
  CHECK_FALSE(splitter.next_line());
  splitter.finish();
  auto tail = splitter.next_line();
  REQUIRE(tail);
  CHECK(tail->text == "tail");
}

TEST_CASE("Oversized line is discarded without buffering it", "[cap:agent-mcp-server][req:MCP input limits]") {
  constexpr std::size_t kLimit = std::size_t{4} << 20U;
  LineSplitter splitter{kLimit};
  const std::string chunk(64 * 1024, 'x');
  std::size_t largest = 0;
  for (std::size_t sent = 0; sent < (std::size_t{5} << 20U); sent += chunk.size()) {
    splitter.feed(chunk);
    largest = std::max(largest, splitter.buffered());
  }
  splitter.feed("\n{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"ping\"}\n");
  // Never more than the limit plus one '\r' held for the discarded line.
  CHECK(largest <= kLimit + 1);
  auto dropped = splitter.next_line();
  REQUIRE(dropped);
  CHECK(dropped->kind == SplitEvent::Kind::too_long);
  auto ping = splitter.next_line();
  REQUIRE(ping);
  CHECK(ping->kind == SplitEvent::Kind::line);
  CHECK_FALSE(splitter.next_line());
}

TEST_CASE("A line exactly at the limit is kept", "[cap:agent-mcp-server][req:MCP input limits]") {
  LineSplitter splitter{8};
  splitter.feed("12345678\r\n123456789\n");
  auto kept = splitter.next_line();
  REQUIRE(kept);
  CHECK(kept->text == "12345678");
  auto dropped = splitter.next_line();
  REQUIRE(dropped);
  CHECK(dropped->kind == SplitEvent::Kind::too_long);
}

TEST_CASE("Invalid UTF-8 lines are reported", "[cap:agent-mcp-server][req:Errors and diagnostic codes]") {
  CHECK(mcp::rpc::is_valid_utf8("plain \xC3\xA9 \xE2\x82\xAC \xF0\x9F\x98\x80"));
  for (const char* bad : {"\xC0\xAF", "\xE0\x80\xAF", "\xED\xA0\x80", "\xF4\x90\x80\x80", "\xFF", "\xC3"}) {
    CHECK_FALSE(mcp::rpc::is_valid_utf8(bad));
  }
  LineSplitter splitter;
  splitter.feed("{\"a\":\"\xC3\"}\n");
  auto event = splitter.next_line();
  REQUIRE(event);
  CHECK(event->kind == SplitEvent::Kind::invalid_utf8);
}

TEST_CASE("Batch refused", "[cap:agent-mcp-server][req:Protocol version and capabilities]") {
  const auto decoded = mcp::rpc::decode_message(parse(R"([{"jsonrpc":"2.0","id":2,"method":"ping"}])"));
  const auto* error = std::get_if<mcp::rpc::DecodeError>(&decoded);
  REQUIRE(error != nullptr);
  CHECK(error->rpc_code == -32600);
  CHECK_FALSE(error->id.has_value());
  CHECK(error->error.code == mcp::codes::kInvalidRequest);
  const Json answer = mcp::rpc::make_error(error->id, error->rpc_code, error->error);
  CHECK(answer["id"].is_null());
  CHECK(answer["error"]["code"] == -32600);
  CHECK(answer["error"]["data"]["code"] == "MCP-PROTO-002");
}

TEST_CASE("Request id forms", "[cap:agent-mcp-server][req:MCP input limits]") {
  using mcp::rpc::Message;
  const auto ok_int = mcp::rpc::decode_message(parse(R"({"jsonrpc":"2.0","id":9007199254740991,"method":"ping"})"));
  REQUIRE(std::holds_alternative<Message>(ok_int));
  CHECK(std::get<Message>(ok_int).id->to_json() == Json(9007199254740991LL));
  const auto ok_neg = mcp::rpc::decode_message(parse(R"({"jsonrpc":"2.0","id":-9007199254740991,"method":"ping"})"));
  CHECK(std::holds_alternative<Message>(ok_neg));
  const std::string long_id(257, 'a');
  for (const std::string& bad :
       {std::string{R"({"jsonrpc":"2.0","id":9007199254740992,"method":"ping"})"},
        std::string{R"({"jsonrpc":"2.0","id":1.5,"method":"ping"})"},
        std::string{R"({"jsonrpc":"2.0","id":null,"method":"ping"})"},
        std::string{R"({"jsonrpc":"2.0","id":[1],"method":"ping"})"},
        R"({"jsonrpc":"2.0","id":")" + long_id + R"(","method":"ping"})"}) {
    INFO(bad);
    const auto decoded = mcp::rpc::decode_message(parse(bad));
    const auto* error = std::get_if<mcp::rpc::DecodeError>(&decoded);
    REQUIRE(error != nullptr);
    CHECK(error->rpc_code == -32600);
    CHECK(error->error.code == mcp::codes::kInvalidRequest);
  }
  const auto ok_string =
      mcp::rpc::decode_message(parse(R"({"jsonrpc":"2.0","id":")" + std::string(256, 'a') + R"(","method":"ping"})"));
  CHECK(std::holds_alternative<Message>(ok_string));
}

TEST_CASE("Message kinds and member checks", "[cap:agent-mcp-server][req:Errors and diagnostic codes]") {
  using mcp::rpc::Message;
  const auto note = mcp::rpc::decode_message(parse(R"({"jsonrpc":"2.0","method":"notifications/initialized"})"));
  REQUIRE(std::holds_alternative<Message>(note));
  CHECK(std::get<Message>(note).kind == Message::Kind::notification);
  const auto response = mcp::rpc::decode_message(parse(R"({"jsonrpc":"2.0","id":5,"result":{}})"));
  REQUIRE(std::holds_alternative<Message>(response));
  CHECK(std::get<Message>(response).kind == Message::Kind::response);
  const auto no_version = mcp::rpc::decode_message(parse(R"({"id":3,"method":"ping"})"));
  REQUIRE(std::holds_alternative<mcp::rpc::DecodeError>(no_version));
  CHECK(std::get<mcp::rpc::DecodeError>(no_version).id == mcp::rpc::RequestId{3});
  const auto array_params = mcp::rpc::decode_message(parse(R"({"jsonrpc":"2.0","id":4,"method":"x","params":[1]})"));
  REQUIRE(std::holds_alternative<mcp::rpc::DecodeError>(array_params));
  CHECK(std::get<mcp::rpc::DecodeError>(array_params).rpc_code == -32602);
  const auto bad_note = mcp::rpc::decode_message(parse(R"({"jsonrpc":"2.0","method":"x","params":1})"));
  REQUIRE(std::holds_alternative<mcp::rpc::DecodeError>(bad_note));
  CHECK(std::get<mcp::rpc::DecodeError>(bad_note).notification);
}

TEST_CASE("Errors carry the Hefesto code", "[cap:agent-mcp-server][req:Errors and diagnostic codes]") {
  CHECK(mcp::rpc::rpc_code_of(mcp::codes::kParseError) == -32700);
  CHECK(mcp::rpc::rpc_code_of(mcp::codes::kMessageTooLong) == -32700);
  CHECK(mcp::rpc::rpc_code_of(mcp::codes::kTooDeep) == -32700);
  CHECK(mcp::rpc::rpc_code_of(mcp::codes::kNotInitialized) == -32600);
  CHECK(mcp::rpc::rpc_code_of(mcp::codes::kDuplicateId) == -32600);
  CHECK(mcp::rpc::rpc_code_of(mcp::codes::kUnknownMethod) == -32601);
  CHECK(mcp::rpc::rpc_code_of(mcp::codes::kUnknownTool) == -32602);
  CHECK(mcp::rpc::rpc_code_of(mcp::codes::kSchemaMismatch) == -32602);
  CHECK(mcp::rpc::rpc_code_of(mcp::codes::kUnknownResource) == -32002);
  CHECK(mcp::rpc::rpc_code_of("CMD-INTERNAL-001") == -32603);
  Json extra = Json::object();
  extra["uri"] = "hefesto://cell/x";
  const Json e = mcp::rpc::make_error(mcp::rpc::RequestId{"a"}, -32002,
                                      diag::make(mcp::codes::kUnknownResource, "Unknown resource"), extra);
  CHECK(mcp::write_json(e) ==
        R"({"jsonrpc":"2.0","id":"a","error":{"code":-32002,"message":"Unknown resource","data":{"code":"MCP-RES-001","uri":"hefesto://cell/x"}}})");
}
