// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The adapters from McpEndpoint to the ports of the MCP screens
// (mcp_endpoint_adapter.hpp; m11-agent-mcp-server round-2 integration):
// the sheet's McpEndpointPort and the scratch review's McpScratchPort over
// the headless desktop test host.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "endpoint/desk_host.hpp"
#include "hefesto/shell/mcp_endpoint_adapter.hpp"

namespace mcp = hefesto::mcp;
namespace smcp = hefesto::shell::mcp;
using hefesto::mcp::test::DeskHost;
using hefesto::mcp::test::JsonValue;
using hefesto::mcp::tools::ToolClass;

namespace {

const JsonValue kPaint = {{"layer", "metal1"}, {"rects", {{0, 0, 1, 1}}}};

smcp::EndpointPortAdapter port_for(DeskHost& host) {
  return smcp::EndpointPortAdapter{host.endpoint(), [&host] { return host.options(); }};
}

}  // namespace

TEST_CASE("connection numbers of the endpoint snapshot", "[cap:agent-mcp-server][req:Desktop endpoint]") {
  CHECK(smcp::connection_number("12") == 12U);
  CHECK_FALSE(smcp::connection_number(""));
  CHECK_FALSE(smcp::connection_number("1x"));
  CHECK_FALSE(smcp::connection_number("-1"));
}

TEST_CASE("the sheet's endpoint port enables, lists clients, disconnects and disables",
          "[cap:agent-mcp-server][req:Desktop endpoint]") {
  DeskHost host;
  mcp::test::opt_in(host.options().settings, host.options().project, {ToolClass::read});
  auto port = port_for(host);
  CHECK_FALSE(port.snapshot().enabled);
  REQUIRE(port.enable(smcp::McpEnableOptions{"/work", {}, false}).ok());
  host.start_loop();
  auto snap = port.snapshot();
  REQUIRE(snap.enabled);
  CHECK(snap.socket_path == host.endpoint().state().socket.string());
  CHECK(snap.clients.empty());

  auto client = host.client("inspector");
  REQUIRE(host.wait_clients(1));
  snap = port.snapshot();
  REQUIRE(snap.clients.size() == 1);
  CHECK(snap.clients[0].connection_id == std::to_string(host.endpoint().state().clients[0].connection));
  CHECK_FALSE(snap.clients[0].scratch);

  port.disconnect("not-a-number");  // ignored
  CHECK(port.snapshot().clients.size() == 1);
  port.disconnect(snap.clients[0].connection_id);
  CHECK(client->closed_by_peer());
  CHECK(host.wait_clients(0));

  port.disable();
  CHECK(port.snapshot() == smcp::McpEndpointSnapshot{});
}

TEST_CASE("the sheet's endpoint port refuses to start without the user's opt-in",
          "[cap:agent-mcp-server][req:Disabled by default, per-project opt-in]") {
  DeskHost host;
  auto port = port_for(host);
  const auto status = port.enable(smcp::McpEnableOptions{"/work", {}, false});
  REQUIRE_FALSE(status.ok());
  CHECK(status.error().code == "MCP-SAFETY-001");
  CHECK_FALSE(port.snapshot().enabled);
}

TEST_CASE("the scratch review's port lists, applies the checked cells and discards",
          "[cap:agent-mcp-server][req:Scratch-session isolation]") {
  DeskHost host;
  host.session().ok("cellname create top");
  host.session().ok("load top");
  mcp::test::opt_in(host.options().settings, host.options().project, {ToolClass::read, ToolClass::edit}, true);
  auto port = port_for(host);
  REQUIRE(port.enable(smcp::McpEnableOptions{"/work", {}, true}).ok());
  host.start_loop();
  auto client = host.client();
  REQUIRE(client->call(1, "open_cell", {{"cell", "top"}}));
  REQUIRE(client->call(2, "paint", kPaint));
  REQUIRE(client->call(3, "new_cell", {{"cell", "extra"}}));
  REQUIRE(client->call(4, "open_cell", {{"cell", "extra"}}));
  REQUIRE(client->call(5, "paint", kPaint));
  host.stop_loop();  // the test is the command thread now

  const auto snap = port.snapshot();
  REQUIRE(snap.clients.size() == 1);
  CHECK(snap.clients[0].scratch);
  const auto id = host.endpoint().state().clients[0].connection;
  smcp::ScratchPortAdapter scratch{host.endpoint(), host.session().editor(), id, "claude-code"};
  CHECK(scratch.client() == "claude-code");
  auto cells = scratch.changed_cells();
  REQUIRE(cells.size() == 2);
  CHECK(cells[0].name == "extra");
  CHECK(cells[0].change == smcp::ScratchChange::created);
  CHECK_FALSE(cells[0].layout_bbox);
  CHECK(cells[1].name == "top");
  CHECK(cells[1].change == smcp::ScratchChange::modified);
  CHECK(cells[1].layout_bbox);
  CHECK(cells[1].scratch_bbox != *cells[1].layout_bbox);  // painted only in the scratch session

  // Only the checked row is applied; the other stays changed.
  auto applied = scratch.apply({"top"});
  REQUIRE(applied.ok());
  CHECK(applied.value().cells == std::vector<std::string>{"top"});
  CHECK(applied.value().undo_step == "Apply agent changes (claude-code)");
  CHECK(host.session().layout().find("metal1") != std::string::npos);
  cells = scratch.changed_cells();
  REQUIRE(cells.size() == 1);
  CHECK(cells[0].name == "extra");

  scratch.discard();
  CHECK(scratch.changed_cells().empty());
}
