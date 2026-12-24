// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The MCP endpoint of a desktop session (capability agent-mcp-server
// "Desktop endpoint", "Desktop approval and activity", "Scratch-session
// isolation", "Confidential projects", "No network access and no model
// calls"; Q-AGENT-9, -10, -19, -20, -28; openspec/changes/m11-agent-mcp-server
// design D7, D12, D14, D15):
//
//   - enable() checks the start conditions (the user's opt-in, the project's
//     narrowing, confidentiality: MCP-SAFETY-001..003), opens the audit log
//     (MCP-SAFETY-004), removes stale descriptors, listens on the per-user
//     socket `<pid>.sock` (platform_posix::LocalSocketListener) and writes
//     the descriptor `<pid>.json` (mode 0600) with a 256-bit token from the
//     platform's secure random source;
//   - every accepted connection gets its own mcp::Server, all sharing one
//     CallQueue in manual mode: the shell's command loop calls drain_one()
//     between user commands, so agent calls run on the command thread and
//     never while a user command or script runs (design D7);
//   - `edit` and `run` calls ask the injected approver (the approval card)
//     unless the opt-in approves without asking or the user allowed the tool
//     for that connection;
//   - with the scratch option each connection works in its own
//     mcp::scratch::ScratchSession; apply_scratch() copies its changed cells
//     into the user's session as one undo step;
//   - disable() closes every connection (a running call is stopped) and
//     removes the socket and the descriptor.
//
// No window, GPU or Raven code: the shell's MCP sheet, approval card and
// activity panel (workstream SHELL) drive this class through its public
// interface and the callbacks of McpEndpointOptions.
//
// Owner: ENDPOINT (m11-agent-mcp-server design D3).

#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/app/settings_stack.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/mcp/server/approver.hpp"
#include "hefesto/mcp/server/audit_sink.hpp"
#include "hefesto/mcp/server/provenance.hpp"
#include "hefesto/mcp/server/server.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"

namespace hefesto::cmd {
class Dispatcher;
}
namespace hefesto::editor {
struct EditorState;
}
namespace hefesto::mcp {
class Clock;
}

namespace hefesto::shell {

/// The desktop session the endpoint serves (not owned; must outlive it).
struct McpSessionPorts {
  cmd::Dispatcher* dispatcher = nullptr;   // the session's dispatcher (required)
  editor::EditorState* editor = nullptr;   // the session's state (required)
  /// For scratch sessions: the session's commands, host services and typed
  /// settings, and the host mechanisms a new editor state needs.
  const cmd::CommandRegistry* commands = nullptr;  // null: the dispatcher's
  std::optional<platform::PlatformServices> services;  // required with the scratch option
  settings::ProjectSettings project;
  std::function<void(editor::EditorState&)> prepare_scratch;
  /// The sandboxed file system agent commands use (null: the dispatcher's).
  platform::FileSystem* tool_files = nullptr;
  /// Path checks and file URIs of tool arguments (see hefesto::mcp::SessionHost).
  hefesto::mcp::PathCheck check_path;
  std::function<std::string(std::string_view)> file_uri;
};

/// One line for the MCP Activity panel about the endpoint itself (calls
/// are in the audit log the panel reads).
struct McpEndpointEvent {
  enum class Kind : std::uint8_t { connected, disconnected, refused, client_named, scratch_applied };
  Kind kind = Kind::connected;
  std::uint64_t connection = 0;  // 0 for a refused attempt
  std::string client;            // clientInfo.name once known
  std::optional<diag::Diagnostic> diagnostic;  // refused: MCP-ENDPOINT-002/-003/-004
  std::vector<std::string> cells;              // scratch_applied
};

struct McpEndpointOptions {
  std::filesystem::path project;      // the project folder (canonicalized by enable())
  /// The session's settings stack (built-in, PDK, user preferences,
  /// project): the opt-in (user layer only), the project's narrowing, the
  /// confidential state and the audit retention.
  app::SettingsStack settings;
  /// The PDK the project's hefesto.project pins (variant, family), for the
  /// user's per-PDK confidential mark (Q-AGENT-5, -63); empty: none.
  std::vector<std::string> pdk_names;
  std::filesystem::path socket_dir;   // empty: platform_posix::default_socket_dir()
  bool scratch = false;               // the sheet's scratch mode
  hefesto::mcp::Approver* approver = nullptr;  // the approval card (required unless approve without asking)
  /// The approval card told which connection asks (the main window's
  /// wiring, McpWindowWiring): when set, used instead of `approver`.
  std::function<hefesto::mcp::Decision(std::uint64_t connection, const hefesto::mcp::ApprovalRequest& request,
                              std::chrono::seconds timeout)>
      ask;
  /// Sees each audit record of `connection` before it is written, on the
  /// thread that writes it (the MCP Activity panel's approval column and
  /// the canvas highlight of an edit); may change it.
  std::function<void(std::uint64_t connection, hefesto::mcp::AuditRecord& record)> annotate_audit;
  /// Answers a card of `connection` with deny now (its connection closes).
  std::function<void(std::uint64_t connection)> withdraw_approvals;
  std::function<void(const McpEndpointEvent&)> on_event;  // called on any thread
  hefesto::mcp::Clock* clock = nullptr;        // null: steady clock (tests: a fake clock)
  hefesto::mcp::LogLevel level = hefesto::mcp::LogLevel::warning;
  std::string server_version;         // empty: Hefesto's version
  /// The audit log's file system and clock (tests); null: the local disk.
  platform::FileSystem* audit_files = nullptr;
  std::function<std::chrono::system_clock::time_point()> audit_now;
  std::uint64_t audit_max_file = 0;   // 0: the default (64 MiB)
  /// Tool calls per connection per rate window (Limits::max_calls_per_window);
  /// 0: the default (100). Not a user setting: only bench/mcp's desktop probe
  /// raises it (Q-AGENT-78).
  std::size_t max_calls_per_window = 0;
};

/// One attached client.
struct McpClientState {
  std::uint64_t connection = 0;
  std::string client;            // clientInfo.name ("" until initialize)
  std::size_t pending = 0;       // calls queued or running
  bool waiting_for_approval = false;
};

/// What the sheet and the status chip show.
struct McpEndpointState {
  bool enabled = false;
  std::filesystem::path socket;
  std::filesystem::path descriptor;
  std::string session_id;
  std::vector<McpClientState> clients;
  std::size_t waiting_for_approval = 0;
};

class McpEndpoint {
 public:
  explicit McpEndpoint(McpSessionPorts session);
  ~McpEndpoint();
  McpEndpoint(const McpEndpoint&) = delete;
  McpEndpoint& operator=(const McpEndpoint&) = delete;

  /// Whether the endpoint may start for `options` (MCP-SAFETY-001..003; a
  /// malformed opt-in counts as not enabled); nothing is started.
  [[nodiscard]] static diag::Status check_start(const McpEndpointOptions& options);

  /// Starts the endpoint (see the file comment). MCP-SAFETY-001..004,
  /// MCP-ENDPOINT-001 (unsafe socket directory) when it cannot.
  [[nodiscard]] diag::Status enable(McpEndpointOptions options);
  /// Closes every connection and removes the socket and the descriptor.
  /// Must not be called from inside a call (from an approver's ask()).
  void disable();
  [[nodiscard]] bool enabled() const noexcept;

  /// Command thread, between user commands: runs the oldest queued agent
  /// call; false when none is queued.
  bool drain_one();
  /// Agent calls queued or running, over every connection.
  [[nodiscard]] std::size_t pending() const;

  [[nodiscard]] McpEndpointState state() const;
  /// Closes one connection (the sheet's Disconnect).
  void disconnect(std::uint64_t connection);
  /// "Allow this tool for this connection" of the approval card: later
  /// calls of `tool` from `connection` run without a card.
  void allow_tool(std::uint64_t connection, std::string tool);

  /// The cells the scratch session of `connection` changed (empty without
  /// the scratch option). Command thread only, like the two below: the
  /// scratch state is what that thread's calls change.
  [[nodiscard]] std::vector<std::string> scratch_changed(std::uint64_t connection) const;
  /// The scratch session's state of `connection` (null without one), for
  /// the scratch review's side-by-side view; command thread only.
  [[nodiscard]] const editor::EditorState* scratch_state(std::uint64_t connection) const;
  /// "Apply to my layout": the connection's changed cells (or those of
  /// `cells`, the review's checked rows) copied into the session as one
  /// undo step (command thread only). The applied names.
  [[nodiscard]] diag::Outcome<std::vector<std::string>> apply_scratch(std::uint64_t connection,
                                                                      const std::vector<std::string>& cells = {});
  /// "Discard": the scratch session of `connection` gets the user's current
  /// cells again (hefesto::mcp::scratch::ScratchSession::revert; command thread only).
  [[nodiscard]] diag::Status discard_scratch(std::uint64_t connection);

 private:
  class Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace hefesto::shell
