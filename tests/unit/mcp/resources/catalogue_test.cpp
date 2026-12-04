// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The hefesto:// resources (capability agent-mcp-server "Resources";
// Q-AGENT-25; design D11).
// Owner: TOOLS round 1, RES (openspec/changes/m11-agent-mcp-server tasks.md 8.1-8.2).

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "../parity/mcp_fixture.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/resources/catalogue.hpp"

namespace {

using hefesto::mcp::Json;
using hefesto::mcp::test::McpSession;
namespace codes = hefesto::mcp::codes;
namespace res = hefesto::mcp::resources;

Json read_json(res::Catalogue& c, std::string_view uri) {
  auto r = c.read(uri);
  INFO(uri);
  REQUIRE(r.ok());
  REQUIRE(r.value().size() == 1);
  CHECK(r.value().front().uri == uri);
  CHECK(r.value().front().mime_type == "application/json");
  auto parsed = hefesto::mcp::parse_json(r.value().front().text);
  REQUIRE(parsed.ok());
  return parsed.value();
}

}  // namespace

TEST_CASE("Unknown cell resource", "[cap:agent-mcp-server][req:Resources]") {
  McpSession s;
  res::Catalogue c{s.editor(), {"/work", hefesto::mcp::tools::Grant::read_only()}};
  for (const char* uri : {"hefesto://cell/nosuchcell", "hefesto://drc/nosuchcell", "hefesto://nosuch",
                          "file:///etc/passwd", "hefesto://", "hefesto://cell/", "hefesto://cell/%zz",
                          "hefesto://diagnostics/NOPE-001", "hefesto://cells?limit=0", "hefesto://cells?x=1"}) {
    INFO(uri);
    const auto r = c.read(uri);
    REQUIRE_FALSE(r.ok());
    CHECK(r.error().code == codes::kUnknownResource);
  }
}

TEST_CASE("Static resources list and read", "[cap:agent-mcp-server][req:Resources]") {
  McpSession s;
  s.edit_new("t");
  s.ok("box values 0i 0i 200i 50i; paint metal1");
  res::Catalogue c{s.editor(), {"/work", hefesto::mcp::tools::Grant::read_only()}};
  const auto page = c.list(std::nullopt, 100);
  REQUIRE(page.ok());
  REQUIRE(page.value().resources.size() == 5);
  CHECK(page.value().resources.front().uri == "hefesto://cells");
  const auto two = c.list(std::nullopt, 2);
  REQUIRE(two.ok());
  REQUIRE(two.value().next_after.has_value());
  const auto rest = c.list(two.value().next_after, 100);
  REQUIRE(rest.ok());
  CHECK(rest.value().resources.size() == 3);

  const Json session = read_json(c, "hefesto://session");
  CHECK(session.at("edit_cell") == "t");
  CHECK(session.at("classes") == "read");
  CHECK(session.at("internal_unit_um") == "0.01");
  CHECK(read_json(c, "hefesto://tech").at("name") == "mcptest");
  CHECK(read_json(c, "hefesto://tech/layers").size() == 3);
  // Same function as the tech_rules tool (design D11).
  CHECK(read_json(c, "hefesto://tech/rules") == s.ok_call("tech_rules").structured);
  const Json cell = read_json(c, "hefesto://cell/t");
  CHECK(cell.at("bbox") == Json::array({"0", "0", "2", "0.5"}));
  CHECK(read_json(c, "hefesto://lvs/t").at("result").is_null());
  CHECK(read_json(c, "hefesto://drc/t").at("error_tiles") == 0);

  const auto diag = c.read("hefesto://diagnostics/MCP-RES-001");
  REQUIRE(diag.ok());
  CHECK(diag.value().front().mime_type == "text/plain");
  CHECK(diag.value().front().text.starts_with("MCP-RES-001: "));
}

TEST_CASE("hefesto://cells pages with a cursor", "[cap:agent-mcp-server][req:Resources]") {
  McpSession s;
  for (const char* name : {"a", "b", "c"}) {
    s.edit_new(name);
  }
  res::Catalogue c{s.editor(), {"/work", hefesto::mcp::tools::Grant::read_only()}};
  const Json all = read_json(c, "hefesto://cells");
  REQUIRE(all.at("cells").size() >= 3);
  const Json first = read_json(c, "hefesto://cells?limit=1");
  REQUIRE(first.at("cells").size() == 1);
  const std::string cursor = first.at("nextCursor").get<std::string>();
  std::string escaped;
  for (const char ch : cursor) {
    escaped += ch == '=' ? std::string{"%3D"} : ch == '+' ? std::string{"%2B"} : ch == '/' ? "%2F" : std::string{ch};
  }
  const Json second = read_json(c, "hefesto://cells?limit=1&cursor=" + escaped);
  REQUIRE(second.at("cells").size() == 1);
  CHECK(second.at("cells").at(0) == all.at("cells").at(1));
}

TEST_CASE("hefesto://cells lists the cells in list_cells' order", "[cap:agent-mcp-server][req:Resources]") {
  McpSession s;
  for (const char* name : {"t10", "b", "t9", "a"}) {
    s.edit_new(name);
  }
  res::Catalogue c{s.editor(), {"/work", hefesto::mcp::tools::Grant::read_only()}};
  Json tool = s.ok_call("list_cells").structured;
  tool.erase("diagnostics");
  CHECK(read_json(c, "hefesto://cells") == tool);
}

TEST_CASE("Resource templates", "[cap:agent-mcp-server][req:Resources]") {
  McpSession s;
  res::Catalogue c{s.editor(), {"/work", hefesto::mcp::tools::Grant::all()}};
  const auto templates = c.templates();
  REQUIRE(templates.size() == 4);
  CHECK(templates[0].uri_template == "hefesto://cell/{name}");
  CHECK(templates[3].mime_type == "text/plain");
}
