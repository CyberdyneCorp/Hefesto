// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The MCP Server sheet (board AgentMCP.dc.html pins 2-4; capability
// agent-mcp-server "Disabled by default, per-project opt-in", "Tool classes
// and allowlist", "Confidential projects", "Desktop endpoint", "Platform
// availability"; Q-AGENT-11, -12, -28, -31).
// Owner: SHELL (openspec/changes/m11-agent-mcp-server task 17.2).

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "fake_ports.hpp"
#include "hefesto/app/settings_layers.hpp"
#include "hefesto/app/settings_stack.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/shell/mcp_agent_menu.hpp"
#include "hefesto/shell/mcp_sheet_model.hpp"

namespace {

using namespace hefesto::shell::mcp;
using hefesto::shell::mcp::test::FakeEndpoint;
using hefesto::shell::mcp::test::FakeOptInStore;
using hefesto::mcp::tools::ToolClass;
namespace codes = hefesto::mcp::codes;

struct Sheet {
  FakeEndpoint endpoint;
  FakeOptInStore store;
  McpSheetModel model{endpoint, store};
  explicit Sheet(bool confidential = false, bool ipad = false) {
    model.open(McpSheetInputs{"/home/u/chip", confidential, ipad});
  }
};

}  // namespace

TEST_CASE("sheet opens off; enabling grants read only and shows the readable data",
          "[cap:agent-mcp-server][req:Disabled by default, per-project opt-in]") {
  Sheet s;
  McpSheetView v = s.model.view();
  CHECK_FALSE(v.enable.on);
  CHECK_FALSE(v.edit.enabled);  // nothing to choose while off
  CHECK(v.state_line == "MCP server: off");
  CHECK(v.chip.text == "MCP off");
  CHECK(v.data_categories.empty());
  CHECK_FALSE(v.can_apply);

  s.model.set(SheetToggle::enabled, true);
  v = s.model.view();
  CHECK(v.read.on);
  CHECK_FALSE(v.read.enabled);  // read is always granted once enabled
  CHECK_FALSE(v.edit.on);
  CHECK_FALSE(v.run.on);
  CHECK(v.data_categories == mcp_data_categories());
  CHECK(v.data_categories.size() == 3);
  CHECK(v.can_apply);
  CHECK(v.dirty);

  REQUIRE(s.model.apply().ok());
  REQUIRE(s.endpoint.enables.size() == 1);
  CHECK(s.endpoint.enables[0].optin.classes == std::set<ToolClass>{ToolClass::read});
  CHECK(s.endpoint.enables[0].project == "/home/u/chip");
  CHECK(s.store.records.at("/home/u/chip").enabled);
  v = s.model.view();
  CHECK(v.state_line == "MCP server: listening, 0 clients · /run/user/1000/hefesto/42.sock");
  CHECK(v.data_categories.empty());  // shown while enabling only
  CHECK_FALSE(v.dirty);
}

TEST_CASE("approve without asking needs edit or run and is cleared with them",
          "[cap:agent-mcp-server][req:Tool classes and allowlist]") {
  Sheet s;
  s.model.set(SheetToggle::enabled, true);
  CHECK_FALSE(s.model.view().approve.enabled);
  s.model.set(SheetToggle::approve_without_asking, true);
  CHECK_FALSE(s.model.draft().approve_without_asking);  // read only: nothing would ask
  s.model.set(SheetToggle::edit, true);
  s.model.set(SheetToggle::approve_without_asking, true);
  CHECK(s.model.view().approve.on);
  s.model.set(SheetToggle::edit, false);
  CHECK_FALSE(s.model.draft().approve_without_asking);
  s.model.set(SheetToggle::run, true);
  s.model.set(SheetToggle::approve_without_asking, true);
  s.model.set(SheetToggle::scratch, true);
  REQUIRE(s.model.apply().ok());
  CHECK(s.endpoint.enables.back().optin.classes == std::set<ToolClass>{ToolClass::read, ToolClass::run});
  CHECK(s.endpoint.enables.back().optin.approve_without_asking);
  CHECK(s.endpoint.enables.back().scratch);
}

TEST_CASE("confidential project: enabling is refused without the acknowledgment",
          "[cap:agent-mcp-server][req:Confidential projects]") {
  Sheet s{/*confidential=*/true};
  CHECK(s.model.view().confidential.has_value());
  s.model.set(SheetToggle::enabled, true);
  McpSheetView v = s.model.view();
  CHECK_FALSE(v.can_apply);
  CHECK(v.error.find(codes::kConfidential) != std::string::npos);
  const auto refused = s.model.apply();
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == codes::kConfidential);
  CHECK(s.store.saves == 0);
  CHECK(s.endpoint.enables.empty());

  s.model.set(SheetToggle::confidential_ack, true);
  v = s.model.view();
  CHECK(v.can_apply);
  CHECK(v.error.empty());
  REQUIRE(s.model.apply().ok());
  CHECK(s.store.records.at("/home/u/chip").confidential_ack);

  Sheet plain;  // not confidential: no acknowledgment row
  CHECK_FALSE(plain.model.view().confidential.has_value());
}

TEST_CASE("turning the server off removes the opt-in and stops the endpoint",
          "[cap:agent-mcp-server][req:Disabled by default, per-project opt-in]") {
  Sheet s;
  s.store.records["/home/u/chip"] = hefesto::mcp::safety::OptIn{true, {ToolClass::read, ToolClass::edit}, {}, false, false};
  s.model.open(McpSheetInputs{"/home/u/chip", false, false});
  CHECK(s.model.view().edit.on);
  s.model.set(SheetToggle::enabled, false);
  REQUIRE(s.model.apply().ok());
  CHECK(s.store.records.empty());  // as `hefesto-cli mcp disable`
  CHECK(s.endpoint.disables == 1);
}

TEST_CASE("endpoint failure is shown in the sheet", "[cap:agent-mcp-server][req:Desktop endpoint]") {
  Sheet s;
  s.endpoint.fail = hefesto::diag::make(codes::kEndpointDirectory, "The socket directory is not private.");
  s.model.set(SheetToggle::enabled, true);
  REQUIRE_FALSE(s.model.apply().ok());
  CHECK(s.model.view().error.find("MCP-ENDPOINT-001 The socket directory is not private.") != std::string::npos);
  CHECK(s.model.view().can_apply);  // retry: the endpoint is still off

  OffEndpoint off;  // the stock port before the shell wires the endpoint
  const auto unavailable = off.enable({});
  REQUIRE_FALSE(unavailable.ok());
  CHECK(unavailable.error().code == codes::kEndpointUnavailable);
}

TEST_CASE("attach line and clients with Disconnect", "[cap:agent-mcp-server][req:Desktop endpoint]") {
  CHECK(attach_command_line("/home/u/chip") == "hefesto-cli mcp --attach --project /home/u/chip");
  CHECK(attach_command_line("/home/u/my chip") == "hefesto-cli mcp --attach --project '/home/u/my chip'");
  CHECK(attach_command_line("/tmp/it's") == "hefesto-cli mcp --attach --project '/tmp/it'\\''s'");

  Sheet s;
  s.endpoint.state.enabled = true;
  s.endpoint.state.clients = {McpClient{"c1", "claude-code", "1.0.42", false}, McpClient{"c2", "", "", true}};
  const McpSheetView v = s.model.view();
  CHECK(v.attach_line == "hefesto-cli mcp --attach --project /home/u/chip");
  REQUIRE(v.clients.size() == 2);
  CHECK(v.clients[0].label == "claude-code 1.0.42");
  CHECK(v.clients[1].label == "(initializing)");
  CHECK(v.clients[1].note == "scratch session");
  s.model.disconnect(0);
  CHECK(s.endpoint.disconnected == std::vector<std::string>{"c1"});
  s.model.disconnect(5);  // out of range: ignored
  CHECK(s.endpoint.disconnected.size() == 1);
}

TEST_CASE("a malformed opt-in record shows its warning", "[cap:agent-mcp-server][req:Disabled by default, per-project opt-in]") {
  Sheet s;
  s.store.warning = hefesto::diag::make("MCP-SAFETY-001", "The MCP opt-in of /home/u/chip is malformed; it counts as disabled.");
  s.model.open(McpSheetInputs{"/home/u/chip", false, false});
  CHECK(s.model.view().error.find("malformed") != std::string::npos);
}

TEST_CASE("iPad width: the sheet is unavailable", "[cap:agent-mcp-server][req:Platform availability]") {
  Sheet s{false, /*ipad=*/true};
  const McpSheetView v = s.model.view();
  CHECK_FALSE(v.enable.enabled);
  CHECK_FALSE(v.can_apply);
  CHECK(v.unavailable == mcp_unavailable_text());
}

TEST_CASE("SettingsOptInStore writes the user's preferences, never the project",
          "[cap:agent-mcp-server][req:Disabled by default, per-project opt-in]") {
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, true, true}};
  auto& fs = services.files();
  hefesto::app::SettingsStack stack;
  SettingsOptInStore store{fs, "/prefs/preferences.toml", [&stack]() -> const hefesto::app::SettingsStack& { return stack; }};
  CHECK_FALSE(store.load("/p").optin.enabled);
  hefesto::mcp::safety::OptIn optin;
  optin.enabled = true;
  REQUIRE(store.save("/p", optin).ok());
  REQUIRE(fs.exists("/prefs/preferences.toml"));
  CHECK_FALSE(fs.exists("/p/.hefesto"));
  REQUIRE(hefesto::app::load_preferences(fs, "/prefs/preferences.toml", stack).ok());
  CHECK(store.load("/p").optin.enabled);
  REQUIRE(store.save("/p", std::nullopt).ok());
}
