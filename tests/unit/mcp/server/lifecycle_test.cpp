// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The server lifecycle and method table (m11-agent-mcp-server tasks.md 3.4;
// design D6; Q-AGENT-8, Q-AGENT-17, Q-AGENT-29).

#include <catch2/catch_test_macros.hpp>

#include "hefesto/mcp/codes.hpp"
#include "server/server_fixture.hpp"

using namespace hefesto;
using namespace hefesto::mcp;
using mcp::test::response;

#define PROTO_TAGS "[cap:agent-mcp-server][req:Protocol version and capabilities]"

TEST_CASE("Older protocol requested", PROTO_TAGS) {
  test::ServerHarness h;
  h.start();
  h.send(R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-03-26","capabilities":{},"clientInfo":{"name":"c","version":"1"}}})");
  const auto out = h.lines(1);
  const Json& result = out[0]["result"];
  CHECK(out[0]["id"] == 1);
  CHECK(result["protocolVersion"] == "2025-06-18");
  CHECK(result["capabilities"].contains("tools"));
  CHECK(result["capabilities"]["tools"]["listChanged"] == true);
  CHECK(result["capabilities"]["resources"]["subscribe"] == true);
  CHECK(result["capabilities"]["resources"]["listChanged"] == true);
  CHECK(result["capabilities"].contains("logging"));
  for (const char* absent : {"prompts", "completions", "sampling", "elicitation", "roots"}) {
    CHECK_FALSE(result["capabilities"].contains(absent));
  }
  CHECK(result["serverInfo"]["name"] == "hefesto");
  CHECK(result["serverInfo"]["title"] == "Hefesto");
  CHECK(result["serverInfo"]["version"].is_string());
  const std::string instructions = result["instructions"].get<std::string>();
  CHECK(instructions.find("microns") != std::string::npos);
  CHECK(instructions.find("read,edit,run") != std::string::npos);
  CHECK(instructions.find("list_cells") != std::string::npos);
  h.finish();
  REQUIRE(h.audit.records().size() == 1);
  CHECK(h.audit.records()[0].kind == "initialize");
  CHECK(h.audit.records()[0].extra["requestedProtocolVersion"] == "2025-03-26");
}

TEST_CASE("Request before initialize", PROTO_TAGS) {
  test::ServerHarness h;
  h.start();
  h.send(R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})");
  h.send(R"({"jsonrpc":"2.0","id":2,"method":"ping"})");
  const auto out = h.lines(2);
  CHECK(out[0]["id"] == 1);
  CHECK(out[0]["error"]["code"] == -32600);
  CHECK(out[0]["error"]["data"]["code"] == "MCP-PROTO-005");
  CHECK(out[1]["id"] == 2);
  CHECK(out[1]["result"] == Json::object());
}

TEST_CASE("Second initialize is refused", PROTO_TAGS) {
  test::ServerHarness h;
  h.start();
  h.initialize();
  h.send(R"({"jsonrpc":"2.0","id":7,"method":"initialize","params":{"protocolVersion":"2025-06-18"}})");
  const auto out = h.lines(2);
  CHECK(out[1]["error"]["code"] == -32600);
  CHECK(out[1]["error"]["data"]["code"] == "MCP-PROTO-005");
}

TEST_CASE("Batch refused by the server", PROTO_TAGS) {
  test::ServerHarness h;
  h.start();
  h.initialize();
  h.send(R"([{"jsonrpc":"2.0","id":2,"method":"ping"}])");
  h.send(R"({"jsonrpc":"2.0","id":3,"method":"ping"})");
  const auto out = h.lines(3);
  CHECK(out[1]["id"].is_null());
  CHECK(out[1]["error"]["code"] == -32600);
  CHECK(out[1]["error"]["data"]["code"] == "MCP-PROTO-002");
  CHECK(out[2]["id"] == 3);  // request 2 was never answered
  h.finish();
  CHECK(h.all().size() == 3);
}

TEST_CASE("Unknown methods and notifications", PROTO_TAGS) {
  test::ServerHarness h;
  h.start();
  h.initialize();
  h.send(R"({"jsonrpc":"2.0","method":"notifications/whatever","params":{}})");
  h.send(R"({"jsonrpc":"2.0","id":"x","method":"prompts/list"})");
  h.send(R"({"jsonrpc":"2.0","id":5,"result":{}})");  // a response: ignored
  h.send(R"({"jsonrpc":"2.0","id":"y","method":"resources/subscribe","params":{"uri":"hefesto://session"}})");
  const auto out = h.lines(3);
  CHECK(out[1]["id"] == "x");
  CHECK(out[1]["error"]["code"] == -32601);
  CHECK(out[1]["error"]["data"]["code"] == "MCP-PROTO-003");
  CHECK(out[2]["id"] == "y");
  // Subscriptions are implemented (task 8.4); a provider with no resources
  // subscribes nothing.
  CHECK(out[2]["error"]["code"] == -32602);
  CHECK(out[2]["error"]["data"]["code"] == "MCP-RES-002");
}

TEST_CASE("Parse errors keep the server running", "[cap:agent-mcp-server][req:Errors and diagnostic codes]") {
  test::ServerHarness h;
  h.start();
  h.send("{not json");
  h.send_raw("{\"a\":\"\xC3\"}\n");
  h.send("");
  h.send(R"({"jsonrpc":"2.0","id":1,"method":"ping"})");
  const auto out = h.lines(3);
  CHECK(out[0]["id"].is_null());
  CHECK(out[0]["error"]["code"] == -32700);
  CHECK(out[0]["error"]["data"]["code"] == "MCP-PROTO-001");
  CHECK(out[1]["error"]["code"] == -32700);
  CHECK(out[1]["error"]["data"]["code"] == "MCP-PROTO-001");
  CHECK(out[2]["id"] == 1);
}

TEST_CASE("Oversized line answered once", "[cap:agent-mcp-server][req:MCP input limits]") {
  test::ServerHarness h;
  h.start();
  h.send(std::string(5U << 20U, 'x'));
  h.send(R"({"jsonrpc":"2.0","id":1,"method":"ping"})");
  const auto out = h.lines(2);
  CHECK(out[0]["id"].is_null());
  CHECK(out[0]["error"]["code"] == -32700);
  CHECK(out[0]["error"]["data"]["code"] == "MCP-LIMIT-001");
  CHECK(out[1]["id"] == 1);
  CHECK(out[1]["result"] == Json::object());
}

TEST_CASE("Deep nesting through the server", "[cap:agent-mcp-server][req:MCP input limits]") {
  test::ServerHarness h;
  h.start();
  h.initialize();
  h.send(R"({"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"paint","arguments":{"x":)" +
         std::string(100, '[') + std::string(100, ']') + "}}}");
  const auto out = h.lines(2);
  CHECK(out[1]["error"]["code"] == -32700);
  CHECK(out[1]["error"]["data"]["code"] == "MCP-LIMIT-002");
}

TEST_CASE("Logging level and notifications/message", PROTO_TAGS) {
  test::ServerHarness h;
  h.start();
  h.server->log(diag::make("CMD-SESSION-001", "kept until initialize"));  // error: above warning
  h.server->log(diag::Diagnostic{diag::Severity::info, "CMD-SESSION-001", "below the level", {}, {}});
  h.initialize();
  auto out = h.lines(2);
  CHECK(out[0]["id"] == 0);
  CHECK(out[1]["method"] == "notifications/message");
  CHECK(out[1]["params"]["level"] == "error");
  CHECK(out[1]["params"]["data"]["code"] == "CMD-SESSION-001");
  h.send(R"({"jsonrpc":"2.0","id":1,"method":"logging/setLevel","params":{"level":"info"}})");
  h.send(R"({"jsonrpc":"2.0","id":2,"method":"logging/setLevel","params":{"level":"loud"}})");
  out = h.lines(4);
  CHECK(out[2]["result"] == Json::object());
  CHECK(out[3]["error"]["code"] == -32602);
  h.server->log(diag::Diagnostic{diag::Severity::info, "CMD-SESSION-001", "now sent", {}, {}});
  out = h.lines(5);
  CHECK(out[4]["params"]["level"] == "info");
}

TEST_CASE("Tool listing pages with cursors", "[cap:agent-mcp-server][req:Tool classes and allowlist]") {
  test::ServerHarness h;
  h.config.limits.default_page = 2;
  for (const char* name : {"c_tool", "a_tool", "b_tool"}) {
    REQUIRE(h.registry.add(test::descriptor(name, tools::ToolClass::read), [](tools::CallContext&, const Json&) {
      return tools::ToolResult::ok("");
    }).ok());
  }
  h.start();
  h.initialize();
  h.send(R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})");
  auto out = h.lines(2);
  const Json& first = out[1]["result"];
  REQUIRE(first["tools"].size() == 2);
  CHECK(first["tools"][0]["name"] == "a_tool");
  CHECK(first["tools"][1]["name"] == "b_tool");
  CHECK(first["tools"][0]["annotations"]["readOnlyHint"] == true);
  CHECK(first["tools"][0]["inputSchema"]["properties"].contains("timeout_s"));
  CHECK(first["tools"][0]["outputSchema"]["properties"].contains("diagnostics"));
  REQUIRE(first.contains("nextCursor"));
  h.send(R"({"jsonrpc":"2.0","id":2,"method":"tools/list","params":{"cursor":)" + write_json(first["nextCursor"]) +
         "}}");
  h.send(R"({"jsonrpc":"2.0","id":3,"method":"tools/list","params":{"cursor":"bm90IGEgY3Vyc29y"}})");
  out = h.lines(4);
  CHECK(out[2]["result"]["tools"].size() == 1);
  CHECK(out[2]["result"]["tools"][0]["name"] == "c_tool");
  CHECK_FALSE(out[2]["result"].contains("nextCursor"));
  CHECK(out[3]["error"]["code"] == -32602);
  CHECK(out[3]["error"]["data"]["code"] == "MCP-PROTO-004");
}

TEST_CASE("Cursors are opaque and checked", "[cap:agent-mcp-server][req:MCP input limits]") {
  const Cursor c{CursorKind::cells, "inv_1"};
  const auto back = Cursor::decode(c.encode(), CursorKind::cells);
  REQUIRE(back.ok());
  CHECK(back.value() == c);
  CHECK(Cursor::decode(c.encode(), CursorKind::tools).error().code == codes::kInvalidParams);
  CHECK_FALSE(Cursor::decode("!!!!", CursorKind::cells).ok());
  CHECK_FALSE(Cursor::decode("AQ==", CursorKind::cells).ok());  // too short
  CHECK_FALSE(Cursor::decode("AgRh", CursorKind::cells).ok());  // version 2
  CHECK(base64_decode("YQ=") == std::nullopt);
  CHECK(base64_decode("YR==") == std::nullopt);  // non-canonical padding bits
  CHECK(base64_encode("hefesto") == "aGVmZXN0bw==");
  CHECK(base64_decode("aGVmZXN0bw==") == "hefesto");
}

TEST_CASE("Logs before initialize are bounded", "[cap:agent-mcp-server][req:MCP input limits]") {
  // Regression: every message logged while the server waited for
  // `initialize` was kept, so a client streaming response-shaped lines
  // with --log-level info grew memory without bound.
  test::ServerHarness h;
  h.config.level = LogLevel::info;
  h.start();
  for (int i = 0; i < 1500; ++i) {
    h.send(R"({"jsonrpc":"2.0","id":1,"result":{}})");  // a response: logged at info
  }
  h.initialize();
  h.send(R"({"jsonrpc":"2.0","id":2,"method":"ping"})");
  h.finish();
  std::size_t logged = 0;
  for (const Json& line : h.all()) {
    logged += line.value("method", "") == "notifications/message" ? 1U : 0U;
  }
  CHECK(logged == 1000);  // the 1,000 kept before initialize; the overflow is dropped
}
