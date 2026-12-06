// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Fakes of the MCP desktop ports (mcp_ports.hpp) for the view-model tests.
// Owner: SHELL (openspec/changes/m11-agent-mcp-server tasks 17.2-17.4).

#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/mcp/codes.hpp"
#include "hefesto/shell/mcp_ports.hpp"

namespace hefesto::shell::mcp::test {

class FakeEndpoint final : public McpEndpointPort {
 public:
  diag::Status enable(const McpEnableOptions& options) override {
    enables.push_back(options);
    if (fail) return *fail;
    state.enabled = true;
    state.socket_path = "/run/user/1000/hefesto/42.sock";
    return diag::Done{};
  }
  void disable() override {
    ++disables;
    state = {};
  }
  [[nodiscard]] McpEndpointSnapshot snapshot() const override { return state; }
  void disconnect(std::string_view id) override {
    disconnected.emplace_back(id);
    std::erase_if(state.clients, [id](const McpClient& c) { return c.connection_id == id; });
  }

  McpEndpointSnapshot state;
  std::vector<McpEnableOptions> enables;
  int disables = 0;
  std::vector<std::string> disconnected;
  std::optional<diag::Diagnostic> fail;
};

class FakeOptInStore final : public McpOptInStore {
 public:
  [[nodiscard]] hefesto::mcp::safety::LoadedOptIn load(const platform::Path& project) const override {
    hefesto::mcp::safety::LoadedOptIn loaded;
    if (const auto it = records.find(project.generic_string()); it != records.end()) loaded.optin = it->second;
    loaded.warning = warning;
    return loaded;
  }
  [[nodiscard]] diag::Status save(const platform::Path& project,
                                  const std::optional<hefesto::mcp::safety::OptIn>& optin) override {
    ++saves;
    if (optin) {
      records[project.generic_string()] = *optin;
    } else {
      records.erase(project.generic_string());
    }
    return diag::Done{};
  }

  std::map<std::string, hefesto::mcp::safety::OptIn> records;
  std::optional<diag::Diagnostic> warning;
  int saves = 0;
};

class FakeScratch final : public McpScratchPort {
 public:
  [[nodiscard]] std::string client() const override { return "claude-code"; }
  [[nodiscard]] std::vector<ScratchCell> changed_cells() const override { return cells; }
  [[nodiscard]] diag::Outcome<ScratchApplied> apply(const std::vector<std::string>& names) override {
    applied.push_back(names);
    if (fail) return *fail;
    ScratchApplied out;
    out.cells = names;
    if (out.cells.empty()) {
      for (const ScratchCell& c : cells) out.cells.push_back(c.name);
    }
    out.undo_step = "MCP apply scratch (claude-code)";
    std::erase_if(cells, [&out](const ScratchCell& c) {
      return std::find(out.cells.begin(), out.cells.end(), c.name) != out.cells.end();
    });
    return out;
  }
  void discard() override {
    ++discards;
    cells.clear();
  }

  std::vector<ScratchCell> cells;
  std::vector<std::vector<std::string>> applied;
  int discards = 0;
  std::optional<diag::Diagnostic> fail;
};

}  // namespace hefesto::shell::mcp::test
