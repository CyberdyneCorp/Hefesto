// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The ports the MCP desktop screens talk through (board
// docs/design/mockups/AgentMCP.dc.html; capability agent-mcp-server
// "Desktop approval and activity", "Desktop endpoint", "Scratch-session
// isolation"; openspec/changes/m11-agent-mcp-server design D14, D15, D19).
// The view models (mcp_sheet_model, mcp_scratch_model, the status chip)
// depend only on these interfaces, so their tests use fakes and the
// screens never include the endpoint or the scratch session:
//   - McpEndpointPort: the desktop endpoint (McpEndpoint, ENDPOINT
//     workstream): enable with the opt-in and options, disable, a snapshot
//     of its state, Disconnect one client;
//   - McpScratchPort: one connection's desktop scratch session
//     (ScratchSession, SCRATCH workstream): the changed cells, Apply as one
//     undo step, Discard;
//   - McpOptInStore: the user's opt-in records (`mcp-optins` in the user
//     settings; hefesto::mcp::safety::load_optin / save_optin). SettingsOptInStore is
//     the implementation over the preferences file.
// The adapters from McpEndpoint and ScratchSession to these ports are
// written where the shell constructs them (main window wiring).
//
// Toolkit-free. Owner: SHELL (m11-agent-mcp-server design D3).

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/app/settings_stack.hpp"
#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/mcp/safety/optin.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::shell::mcp {

/// One attached client (a connection of the endpoint).
struct McpClient {
  std::string connection_id;  // the endpoint's id of the connection
  std::string name;           // clientInfo.name ("" before initialize)
  std::string version;        // clientInfo.version
  bool scratch = false;       // the connection works in a scratch session

  friend bool operator==(const McpClient&, const McpClient&) = default;
};

/// The endpoint's state, read once per frame.
struct McpEndpointSnapshot {
  bool enabled = false;          // listening on the per-user socket
  std::string socket_path;       // `<dir>/<pid>.sock` while enabled
  std::vector<McpClient> clients;
  std::size_t waiting_calls = 0; // calls queued behind the running one

  friend bool operator==(const McpEndpointSnapshot&, const McpEndpointSnapshot&) = default;
};

/// What enabling starts the endpoint with.
struct McpEnableOptions {
  platform::Path project;            // the project folder (canonical)
  hefesto::mcp::safety::OptIn optin;          // as saved
  bool scratch = false;              // new connections get a scratch session
};

class McpEndpointPort {
 public:
  McpEndpointPort() = default;
  McpEndpointPort(const McpEndpointPort&) = delete;
  McpEndpointPort& operator=(const McpEndpointPort&) = delete;
  virtual ~McpEndpointPort() = default;

  /// Starts listening (or applies new options while listening). An error
  /// is shown in the sheet (MCP-ENDPOINT-001, MCP-SAFETY-002, ...).
  [[nodiscard]] virtual diag::Status enable(const McpEnableOptions& options) = 0;
  /// Closes every connection (their running call is cancelled) and removes
  /// the socket and descriptor files.
  virtual void disable() = 0;
  [[nodiscard]] virtual McpEndpointSnapshot snapshot() const = 0;
  /// Closes one connection; unknown ids are ignored.
  virtual void disconnect(std::string_view connection_id) = 0;
};

/// The endpoint before the shell wires the real one: always off, enabling
/// fails with MCP-ENDPOINT-006 (not available in this build), so the menu
/// and the sheet are inert but safe.
class OffEndpoint final : public McpEndpointPort {
 public:
  [[nodiscard]] diag::Status enable(const McpEnableOptions& options) override;
  void disable() override {}
  [[nodiscard]] McpEndpointSnapshot snapshot() const override { return {}; }
  void disconnect(std::string_view) override {}
};

/// How a scratch cell differs from the user's layout.
enum class ScratchChange : std::uint8_t { modified, created };

/// One cell the agent changed in its scratch session.
struct ScratchCell {
  std::string name;
  ScratchChange change = ScratchChange::modified;
  db::Rect scratch_bbox;                // in the scratch session
  std::optional<db::Rect> layout_bbox;  // in the user's layout (none for a created cell)

  friend bool operator==(const ScratchCell&, const ScratchCell&) = default;
};

/// What Apply did.
struct ScratchApplied {
  std::vector<std::string> cells;  // the cells copied into the user's layout
  std::string undo_step;           // the one native undo event's name
};

class McpScratchPort {
 public:
  McpScratchPort() = default;
  McpScratchPort(const McpScratchPort&) = delete;
  McpScratchPort& operator=(const McpScratchPort&) = delete;
  virtual ~McpScratchPort() = default;

  /// The client whose session this is.
  [[nodiscard]] virtual std::string client() const = 0;
  [[nodiscard]] virtual std::vector<ScratchCell> changed_cells() const = 0;
  /// Replaces the user's definitions of `cells` (all changed cells when
  /// empty) inside one undo event.
  [[nodiscard]] virtual diag::Outcome<ScratchApplied> apply(const std::vector<std::string>& cells) = 0;
  /// Destroys the scratch state; the user's layout is unchanged.
  virtual void discard() = 0;
};

class McpOptInStore {
 public:
  McpOptInStore() = default;
  McpOptInStore(const McpOptInStore&) = delete;
  McpOptInStore& operator=(const McpOptInStore&) = delete;
  virtual ~McpOptInStore() = default;

  [[nodiscard]] virtual hefesto::mcp::safety::LoadedOptIn load(const platform::Path& project) const = 0;
  /// nullopt removes the project's record (as `hefesto-cli mcp disable`).
  [[nodiscard]] virtual diag::Status save(const platform::Path& project,
                                          const std::optional<hefesto::mcp::safety::OptIn>& optin) = 0;
};

/// The opt-in store over the user's preferences file: load reads the user
/// layer of the settings stack the shell gives (`stack()` at each call, so
/// a reload is seen), save rewrites the preferences file atomically.
class SettingsOptInStore final : public McpOptInStore {
 public:
  SettingsOptInStore(platform::FileSystem& fs, platform::Path preferences,
                     std::function<const app::SettingsStack&()> stack);

  [[nodiscard]] hefesto::mcp::safety::LoadedOptIn load(const platform::Path& project) const override;
  [[nodiscard]] diag::Status save(const platform::Path& project,
                                  const std::optional<hefesto::mcp::safety::OptIn>& optin) override;

 private:
  platform::FileSystem& fs_;
  platform::Path preferences_;
  std::function<const app::SettingsStack&()> stack_;
};

}  // namespace hefesto::shell::mcp
