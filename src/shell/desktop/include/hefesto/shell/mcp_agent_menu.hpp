// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop registration of the MCP screens, hook H4 of
// openspec/changes/m11-agent-mcp-server (design D3, D19; Q-AGENT-31;
// board docs/design/mockups/AgentMCP.dc.html pins 1 and 6; capability
// agent-mcp-server "Desktop approval and activity", scenario "Agent menu
// and status chip"):
//   - the `Agent` menu with "MCP Server…" and "MCP Activity" (the M11
//     in-app agent adds its items later), placed after Magic's wrapper
//     menus and the Digital menu, before the PDK divider;
//   - the two window commands the items run, `hefesto::mcp_server` and
//     `hefesto::mcp_activity`, so a choice is a logged command. Until the
//     main window registers its actions (set_agent_actions) they open
//     nothing and answer the endpoint's state ("MCP server: off"), so the
//     menu is inert but safe;
//   - the "MCP Activity" panel's `panel` word and title;
//   - the status-bar chip: off, listening, n clients, waiting for approval.
//
// Toolkit-free and unit-tested (tests/unit/mcp/shell/). Owner: SHELL.

#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/shell/mcp_ports.hpp"
#include "hefesto/shell/menu_bar_model.hpp"
#include "hefesto/shell/view_models.hpp"

namespace hefesto::shell::mcp {

inline constexpr std::string_view kAgentMenuTitle = "Agent";
inline constexpr std::string_view kMcpServerLabel = "MCP Server…";
inline constexpr std::string_view kMcpActivityLabel = "MCP Activity";
/// The window commands the menu items run.
inline constexpr std::string_view kMcpServerScript = "hefesto::mcp_server";
inline constexpr std::string_view kMcpActivityScript = "hefesto::mcp_activity";
/// The activity panel's `panel` word and header title.
inline constexpr std::string_view kMcpActivityPanel = "mcpactivity";
inline constexpr std::string_view kMcpActivityTitle = "MCP Activity";

struct AgentMenuInputs {
  bool ipad = false;  // iPad width: the MCP server is not available (design D19)
};

/// The `Agent` menu: "MCP Server…" and "MCP Activity"; at iPad width both
/// disabled with mcp_unavailable_text() as their tooltip.
[[nodiscard]] MenuBarMenu agent_menu(const AgentMenuInputs& inputs);

/// Inserts (or replaces) the Agent menu before the PDK divider.
void add_agent_menu(MenuBarView& view, const AgentMenuInputs& inputs);

/// True for the scripts of the Agent menu's items.
[[nodiscard]] bool is_agent_action(std::string_view script) noexcept;

/// The iPad-width note: the MCP server needs a desktop session.
[[nodiscard]] std::string_view mcp_unavailable_text() noexcept;

/// What the window commands do once the main window wires them.
struct AgentActions {
  std::function<void()> open_server_sheet;      // "MCP Server…"
  std::function<void()> toggle_activity_panel;  // "MCP Activity"
  std::function<McpEndpointSnapshot()> snapshot;  // the endpoint's state for the answer
};

/// Sets (or, with empty functions, clears) the window's actions.
void set_agent_actions(AgentActions actions);

/// Registers `hefesto::mcp_server` and `hefesto::mcp_activity`; the first
/// failure of the registry, if any.
[[nodiscard]] std::optional<diag::Diagnostic> register_agent_commands(cmd::CommandRegistry& registry);

/// The endpoint state as a sentence: "MCP server: off", "MCP server:
/// listening, 2 clients".
[[nodiscard]] std::string endpoint_state_text(const McpEndpointSnapshot& snapshot);

/// The status-bar chip (board pin 6): "MCP off" (info), "MCP listening"
/// (success), "MCP listening · 2 clients" (success), "MCP waiting for
/// approval · 1 client" (warning) while `approvals_pending` > 0.
[[nodiscard]] StatusChip mcp_status_chip(const McpEndpointSnapshot& snapshot, std::size_t approvals_pending);

}  // namespace hefesto::shell::mcp
