// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Agent menu, the MCP window commands and the status chip
// (mcp_agent_menu.hpp). Owner: SHELL.

#include "hefesto/shell/mcp_agent_menu.hpp"

#include <algorithm>
#include <mutex>
#include <utility>

#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/context.hpp"

namespace hefesto::shell::mcp {

namespace {

std::mutex& actions_mutex() {
  static std::mutex mutex;
  return mutex;
}

AgentActions& actions() {
  static AgentActions stored;
  return stored;
}

MenuBarItem action(std::string_view label, std::string_view script, bool ipad) {
  MenuBarItem item;
  item.label = std::string{label};
  item.script = std::string{script};
  if (ipad) {
    item.enabled = false;
    item.tooltip = std::string{mcp_unavailable_text()};
  }
  return item;
}

std::string clients_text(std::size_t n) {
  return std::to_string(n) + (n == 1 ? " client" : " clients");
}

/// Runs the window action `pick` selects, or answers the endpoint state.
cmd::CommandResult window_action(const std::function<void()> AgentActions::*pick, std::string_view opened) {
  std::function<void()> run;
  std::function<McpEndpointSnapshot()> snapshot;
  {
    const std::lock_guard lock{actions_mutex()};
    run = actions().*pick;
    snapshot = actions().snapshot;
  }
  const McpEndpointSnapshot state = snapshot ? snapshot() : McpEndpointSnapshot{};
  if (!run) {
    return cmd::CommandResult::success(endpoint_state_text(state));
  }
  run();
  return cmd::CommandResult::success(std::string{opened} + "; " + endpoint_state_text(state));
}

}  // namespace

MenuBarMenu agent_menu(const AgentMenuInputs& inputs) {
  MenuBarMenu menu;
  menu.title = std::string{kAgentMenuTitle};
  menu.items.push_back(action(kMcpServerLabel, kMcpServerScript, inputs.ipad));
  menu.items.push_back(action(kMcpActivityLabel, kMcpActivityScript, inputs.ipad));
  return menu;
}

void add_agent_menu(MenuBarView& view, const AgentMenuInputs& inputs) {
  const auto existing = std::find_if(view.menus.begin(), view.menus.end(),
                                     [](const MenuBarMenu& m) { return !m.pdk && m.title == kAgentMenuTitle; });
  if (existing != view.menus.end()) {
    *existing = agent_menu(inputs);
    return;
  }
  const std::size_t at = std::min(view.divider, view.menus.size());
  view.menus.insert(view.menus.begin() + static_cast<std::ptrdiff_t>(at), agent_menu(inputs));
  view.divider = at + 1;
}

bool is_agent_action(std::string_view script) noexcept {
  return script == kMcpServerScript || script == kMcpActivityScript;
}

std::string_view mcp_unavailable_text() noexcept {
  return "The MCP server is not available on iPad: an MCP client attaches to a desktop session on Linux or macOS.";
}

void set_agent_actions(AgentActions actions_in) {
  const std::lock_guard lock{actions_mutex()};
  actions() = std::move(actions_in);
}

std::optional<diag::Diagnostic> register_agent_commands(cmd::CommandRegistry& registry) {
  if (auto failed = registry.add(
          {std::string{kMcpServerScript}, std::string{kMcpServerScript},
           "Opens the MCP Server sheet of the Agent menu (enable the server for this project, classes, approval, "
           "scratch mode, the attach command, connected clients) and returns the endpoint's state.",
           [](cmd::CommandContext&, const cmd::Invocation&) {
             return window_action(&AgentActions::open_server_sheet, "MCP Server sheet opened");
           }})) {
    return failed;
  }
  return registry.add({std::string{kMcpActivityScript}, std::string{kMcpActivityScript},
                       "Shows or hides the MCP Activity panel (the calls of MCP clients from the project's audit log) "
                       "and returns the endpoint's state.",
                       [](cmd::CommandContext&, const cmd::Invocation&) {
                         return window_action(&AgentActions::toggle_activity_panel, "MCP Activity panel toggled");
                       }});
}

std::string endpoint_state_text(const McpEndpointSnapshot& snapshot) {
  if (!snapshot.enabled) {
    return "MCP server: off";
  }
  return "MCP server: listening, " + clients_text(snapshot.clients.size());
}

StatusChip mcp_status_chip(const McpEndpointSnapshot& snapshot, std::size_t approvals_pending) {
  if (!snapshot.enabled) {
    return StatusChip{StatusKind::info, "MCP off"};
  }
  const std::size_t n = snapshot.clients.size();
  if (approvals_pending > 0) {
    return StatusChip{StatusKind::warning, "MCP waiting for approval · " + clients_text(n)};
  }
  if (n == 0) {
    return StatusChip{StatusKind::success, "MCP listening"};
  }
  return StatusChip{StatusKind::success, "MCP listening · " + clients_text(n)};
}

}  // namespace hefesto::shell::mcp
