// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The two McpEndpointOptions hooks the main window's wiring uses
// (openspec/changes/m11-agent-mcp-server tasks 17.2, 17.3, round 3; design
// D12, D14): `ask`, the approval card told which connection asks (the
// per-connection card and its "Allow for this connection" grant), and
// `annotate_audit`, which sees each audit record of a connection before it
// is written (the MCP Activity panel's approval column, the canvas
// highlight). Headless desktop test host (desk_host.hpp).
// Owner: SHELL (round 3; the endpoint's own tests are endpoint_test.cpp).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "endpoint/desk_host.hpp"
#include "hefesto/mcp/server/approver.hpp"

namespace mcp = hefesto::mcp;
using hefesto::mcp::test::DeskHost;
using hefesto::mcp::test::JsonValue;

#define APPROVAL_TAGS "[cap:agent-mcp-server][req:Desktop approval and activity]"

namespace {

const JsonValue kPaint = {{"layer", "metal1"}, {"rects", {{0, 0, 1, 1}}}};

void edit_top(DeskHost& host) {
  host.session().ok("cellname create top");
  host.session().ok("load top");
}

// The text of every audit file the endpoint wrote under /work.
std::string audit_text(DeskHost& host) {
  std::string text;
  auto files = host.session().files().list("/work/.hefesto/mcp/audit");
  if (!files.ok()) return text;
  for (const auto& f : files.value()) {
    auto body = host.session().files().read(f);
    if (body.ok()) text += body.value();
  }
  return text;
}

}  // namespace

TEST_CASE("the connection-aware card is asked with the asking connection and decides", APPROVAL_TAGS) {
  DeskHost host;
  edit_top(host);
  std::mutex mutex;
  std::vector<std::uint64_t> asked;
  host.options().ask = [&](std::uint64_t connection, const mcp::ApprovalRequest& request, std::chrono::seconds) {
    const std::lock_guard lock{mutex};
    asked.push_back(connection);
    return request.client == "allowed" ? mcp::Decision::allow : mcp::Decision::deny;
  };
  host.enable();
  auto denied = host.client("denied");
  auto allowed = host.client("allowed");
  REQUIRE(host.wait_clients(2));
  const auto r1 = denied->call(1, "paint", kPaint);
  const auto r2 = allowed->call(2, "paint", kPaint);
  REQUIRE(r1);
  REQUIRE(r2);
  CHECK(mcp::test::has_code(*r1, "MCP-TOOL-005"));
  CHECK_FALSE(r2->at("result").value("isError", false));
  // The plain approver is not asked when the connection-aware card is set.
  CHECK(host.approver().asked().empty());
  const auto clients = host.endpoint().state().clients;
  REQUIRE(clients.size() == 2);
  const std::lock_guard lock{mutex};
  REQUIRE(asked.size() == 2);
  CHECK(asked[0] != asked[1]);
  for (const std::uint64_t id : asked) {
    CHECK((id == clients[0].connection || id == clients[1].connection));
  }
}

TEST_CASE("annotate_audit sees each record of its connection before it is written", APPROVAL_TAGS) {
  DeskHost host;
  edit_top(host);
  std::mutex mutex;
  std::vector<std::string> kinds;
  host.options().annotate_audit = [&](std::uint64_t connection, mcp::AuditRecord& record) {
    const std::lock_guard lock{mutex};
    kinds.push_back(record.kind + ":" + std::to_string(connection));
    if (record.kind == "tool") {
      if (!record.extra.is_object()) record.extra = mcp::Json::object();
      record.extra["approval"] = "without asking";
    }
  };
  host.enable({mcp::tools::ToolClass::read, mcp::tools::ToolClass::edit}, /*approve_without_asking=*/true);
  auto client = host.client();
  REQUIRE(host.wait_clients(1));
  const std::uint64_t id = host.endpoint().state().clients.front().connection;
  const auto r = client->call(1, "paint", kPaint);
  REQUIRE(r);
  CHECK_FALSE(r->at("result").value("isError", false));
  {
    const std::lock_guard lock{mutex};
    CHECK(std::find(kinds.begin(), kinds.end(), "tool:" + std::to_string(id)) != kinds.end());
  }
  // The changed record is what the audit file holds.
  CHECK(audit_text(host).find(R"("approval":"without asking")") != std::string::npos);
}
