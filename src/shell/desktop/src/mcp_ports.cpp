// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The MCP desktop ports' stock implementations (mcp_ports.hpp). Owner: SHELL.

#include "hefesto/shell/mcp_ports.hpp"

#include <utility>

#include "hefesto/mcp/codes.hpp"

namespace hefesto::shell::mcp {

diag::Status OffEndpoint::enable(const McpEnableOptions&) {
  return diag::make(hefesto::mcp::codes::kEndpointUnavailable,
                    "The MCP desktop endpoint is not available in this build; use `hefesto-cli mcp --project <dir>`.");
}

SettingsOptInStore::SettingsOptInStore(platform::FileSystem& fs, platform::Path preferences,
                                       std::function<const app::SettingsStack&()> stack)
    : fs_(fs), preferences_(std::move(preferences)), stack_(std::move(stack)) {}

hefesto::mcp::safety::LoadedOptIn SettingsOptInStore::load(const platform::Path& project) const {
  return hefesto::mcp::safety::load_optin(stack_(), project);
}

diag::Status SettingsOptInStore::save(const platform::Path& project,
                                      const std::optional<hefesto::mcp::safety::OptIn>& optin) {
  return hefesto::mcp::safety::save_optin(fs_, preferences_, project, optin);
}

}  // namespace hefesto::shell::mcp
