// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Hook H4: the Agent menu, its window commands and the status chip (board
// AgentMCP.dc.html pins 1, 6; capability agent-mcp-server "Desktop approval
// and activity", "Platform availability"; Q-AGENT-31).
// Owner: SHELL (openspec/changes/m11-agent-mcp-server task 17.2).

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/shell/mcp_agent_menu.hpp"
#include "parity/mcp_fixture.hpp"
#include "hefesto/shell/menu_bar_model.hpp"
#include "hefesto/shell/view_models.hpp"

namespace {

using namespace hefesto::shell;
using namespace hefesto::shell::mcp;

McpEndpointSnapshot listening(std::size_t clients) {
  McpEndpointSnapshot s;
  s.enabled = true;
  s.socket_path = "/run/user/1000/hefesto/42.sock";
  for (std::size_t i = 0; i < clients; ++i) {
    s.clients.push_back(McpClient{"c" + std::to_string(i), "claude-code", "1.0", false});
  }
  return s;
}

std::vector<std::string> titles(const MenuBarView& view) {
  std::vector<std::string> out;
  for (const MenuBarMenu& m : view.menus) out.push_back(m.title);
  return out;
}

}  // namespace

TEST_CASE("Agent menu and status chip: the menu holds MCP Server… and the chip counts clients",
          "[cap:agent-mcp-server][req:Desktop approval and activity]") {
  // Scenario "Agent menu and status chip": endpoint enabled, two clients attached.
  const MenuBarMenu menu = agent_menu({});
  CHECK(menu.title == "Agent");
  REQUIRE(menu.items.size() == 2);
  CHECK(menu.items[0].label == "MCP Server…");
  CHECK(menu.items[0].script == kMcpServerScript);
  CHECK(menu.items[0].enabled);
  CHECK(menu.items[1].label == "MCP Activity");
  CHECK(is_agent_action(menu.items[1].script));
  CHECK_FALSE(is_agent_action("hefesto::digital_blocks"));

  const StatusChip chip = mcp_status_chip(listening(2), 0);
  CHECK(chip.kind == StatusKind::success);
  CHECK(chip.text == "MCP listening · 2 clients");
  CHECK(chip.label() == std::string{status_glyph(StatusKind::success)} + " MCP listening · 2 clients");
}

TEST_CASE("status chip: off, listening, one client, waiting for approval",
          "[cap:agent-mcp-server][req:Desktop approval and activity]") {
  CHECK(mcp_status_chip({}, 0) == StatusChip{StatusKind::info, "MCP off"});
  CHECK(mcp_status_chip({}, 3) == StatusChip{StatusKind::info, "MCP off"});  // nothing waits while off
  CHECK(mcp_status_chip(listening(0), 0) == StatusChip{StatusKind::success, "MCP listening"});
  CHECK(mcp_status_chip(listening(1), 0).text == "MCP listening · 1 client");
  CHECK(mcp_status_chip(listening(1), 1) == StatusChip{StatusKind::warning, "MCP waiting for approval · 1 client"});
  CHECK(endpoint_state_text({}) == "MCP server: off");
  CHECK(endpoint_state_text(listening(2)) == "MCP server: listening, 2 clients");
}

TEST_CASE("status bar shows the MCP chip only when given", "[cap:agent-mcp-server][req:Desktop approval and activity]") {
  StatusBarInput in;
  CHECK(status_bar_text(in).mcp.empty());
  const std::string before = status_bar_accessible_name(status_bar_text(in));
  in.mcp = mcp_status_chip(listening(2), 0);
  const StatusBarText text = status_bar_text(in);
  CHECK(text.mcp == in.mcp->label());
  CHECK(status_bar_accessible_name(text) == before + ". " + text.mcp);
}

TEST_CASE("Agent menu sits after the Digital menu, before the PDK divider",
          "[cap:agent-mcp-server][req:Desktop approval and activity]") {
  MenuBarView view;
  view.menus = {MenuBarMenu{"File", {}, false, ""}, MenuBarMenu{"Digital", {}, false, ""},
                MenuBarMenu{"Devices 1", {}, true, "Devices 1 · pdk1"}};
  view.divider = 2;
  add_agent_menu(view, {});
  CHECK(titles(view) == std::vector<std::string>{"File", "Digital", "Agent", "Devices 1"});
  CHECK(view.divider == 3);
  add_agent_menu(view, AgentMenuInputs{.ipad = true});  // replaced, not added twice
  CHECK(titles(view).size() == 4);
  CHECK_FALSE(view.menus[2].items[0].enabled);
}

TEST_CASE("iPad width: the MCP items are disabled with the reason", "[cap:agent-mcp-server][req:Platform availability]") {
  const MenuBarMenu menu = agent_menu(AgentMenuInputs{.ipad = true});
  for (const MenuBarItem& item : menu.items) {
    CHECK_FALSE(item.enabled);
    CHECK(item.tooltip == mcp_unavailable_text());
  }
  CHECK(std::string{mcp_unavailable_text()}.find("not available on iPad") != std::string::npos);
}

TEST_CASE("window commands are inert but safe until the window wires them",
          "[cap:agent-mcp-server][req:Desktop approval and activity]") {
  hefesto::mcp::test::McpSession s;
  REQUIRE_FALSE(register_agent_commands(s.commands()).has_value());
  CHECK(register_agent_commands(s.commands()).has_value());  // a second registration is refused
  set_agent_actions({});
  // Not wired: choosing the items answers the endpoint state and opens nothing.
  const auto off = s.run(std::string{kMcpServerScript});
  REQUIRE(off.ok());
  CHECK(off.value.to_string() == "MCP server: off");
  CHECK(s.run(std::string{kMcpActivityScript}).ok());

  int sheets = 0;
  int panels = 0;
  set_agent_actions(AgentActions{[&sheets] { ++sheets; }, [&panels] { ++panels; }, [] { return listening(2); }});
  const auto opened = s.run(std::string{kMcpServerScript});
  REQUIRE(opened.ok());
  CHECK(opened.value.to_string() == "MCP Server sheet opened; MCP server: listening, 2 clients");
  CHECK(s.run(std::string{kMcpActivityScript}).ok());
  CHECK(sheets == 1);
  CHECK(panels == 1);
  set_agent_actions({});
}
