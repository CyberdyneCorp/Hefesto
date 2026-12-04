// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Smoke test of the mcp area (m11-agent-mcp-server tasks.md 2.2): the area
// links, its code table is registered and documented, and CORE-NOTIMPL-013
// is declared.

#include <catch2/catch_test_macros.hpp>

#include "hefesto/diag/codes.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/not_implemented.hpp"

using namespace hefesto;

TEST_CASE("the mcp area links and declares its codes", "[cap:agent-mcp-server][req:Errors and diagnostic codes]") {
  const auto area = diag::find_code_area("mcp");
  REQUIRE(area.has_value());
  CHECK(area->prefix == "MCP");
  CHECK(area->doc == "docs/diagnostics/codes/mcp.md");
  for (const std::string_view code : {mcp::codes::kParseError, mcp::codes::kDuplicateId, mcp::codes::kUnknownTool,
                                      mcp::codes::kNo3dRenderer, mcp::codes::kUnknownLayer, mcp::codes::kResultCut,
                                      mcp::codes::kNotSubscribable, mcp::codes::kAuditNotWritable,
                                      mcp::codes::kEndpointUnavailable}) {
    INFO(code);
    CHECK(diag::find_code(code).has_value());
  }
  const diag::Diagnostic stub = mcp::not_implemented("x");
  CHECK(stub.code == "CORE-NOTIMPL-013");
  CHECK(diag::find_code("CORE-NOTIMPL-013").has_value());
}
