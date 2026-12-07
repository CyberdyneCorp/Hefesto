// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The adapters from the desktop endpoint (McpEndpoint, ENDPOINT) to the
// ports the MCP screens use (mcp_ports.hpp, SHELL); written at the round-2
// integration of openspec/changes/m11-agent-mcp-server (design D14, D15,
// D19; capability agent-mcp-server "Desktop endpoint", "Scratch-session
// isolation"):
//   - EndpointPortAdapter: McpEndpointPort over McpEndpoint. enable() takes
//     the session's options from a factory (settings stack read again, so
//     the opt-in the sheet just saved is seen; approver, events, PDK names)
//     and adds the project folder and the scratch option; the snapshot
//     names each connection by its number;
//   - ScratchPortAdapter: McpScratchPort over one connection's scratch
//     session (McpEndpoint::scratch_changed / apply_scratch /
//     discard_scratch), with each changed cell's bounding box in the
//     scratch session and in the user's layout.
//
// Vulkan-free: built into hefesto_mcp_endpoint, so the headless desktop
// test host tests it. Command thread only, like the McpEndpoint calls it
// makes (scratch review, Disconnect, enable).

#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/shell/mcp_endpoint.hpp"
#include "hefesto/shell/mcp_ports.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::shell::mcp {

class EndpointPortAdapter final : public McpEndpointPort {
 public:
  /// The session's options for one enable (everything but the project and
  /// the scratch option, which come from the sheet).
  using OptionsFactory = std::function<McpEndpointOptions()>;

  /// `endpoint` must outlive the adapter.
  EndpointPortAdapter(McpEndpoint& endpoint, OptionsFactory options);

  [[nodiscard]] diag::Status enable(const McpEnableOptions& options) override;
  void disable() override;
  [[nodiscard]] McpEndpointSnapshot snapshot() const override;
  /// `connection_id` is the decimal connection number of the snapshot;
  /// anything else is ignored.
  void disconnect(std::string_view connection_id) override;

 private:
  McpEndpoint& endpoint_;
  OptionsFactory options_;
  bool scratch_ = false;  // the option of the running endpoint
};

class ScratchPortAdapter final : public McpScratchPort {
 public:
  /// `endpoint` and `user` (the user's session state) must outlive the
  /// adapter; `client` is the connection's clientInfo.name.
  ScratchPortAdapter(McpEndpoint& endpoint, editor::EditorState& user, std::uint64_t connection,
                     std::string client);

  [[nodiscard]] std::string client() const override { return client_; }
  [[nodiscard]] std::vector<ScratchCell> changed_cells() const override;
  [[nodiscard]] diag::Outcome<ScratchApplied> apply(const std::vector<std::string>& cells) override;
  void discard() override;

 private:
  McpEndpoint& endpoint_;
  editor::EditorState& user_;
  std::uint64_t connection_;
  std::string client_;
};

/// The decimal number of a snapshot's connection id; nullopt otherwise.
[[nodiscard]] std::optional<std::uint64_t> connection_number(std::string_view connection_id) noexcept;

}  // namespace hefesto::shell::mcp
