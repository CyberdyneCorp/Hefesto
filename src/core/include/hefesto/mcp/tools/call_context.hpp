// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The context of one tool call (capability agent-mcp-server "Tool registry
// shared with the layout agent", "Cancellation, time limits and progress";
// design D4, D7, D8): the session (dispatcher and editor), the grant, the
// sandboxed file system, the cancel signal, the deadline, the progress sink
// and the hooks of the call path. A tool runs its commands with run(),
// which gives them the origin `agent` (Q-AGENT-14) and stops when the call
// was cancelled or reached its deadline.
//
// The server builds one per call; the in-app agent builds its own. Members
// are pointers so that tests and fuzz targets can run without a session.
//
// Owner: TOOLS root (m11-agent-mcp-server design D3).

#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "hefesto/mcp/limits.hpp"
#include "hefesto/mcp/server/call_control.hpp"
#include "hefesto/mcp/server/provenance.hpp"
#include "hefesto/mcp/tools/grant.hpp"

namespace hefesto::cmd {
class Dispatcher;
}
namespace hefesto::editor {
struct EditorState;
}
namespace hefesto::platform {
class FileSystem;
}

namespace hefesto::mcp {
class Approver;
class AuditSink;
}  // namespace hefesto::mcp

namespace hefesto::mcp::tools {

struct CallContext {
  cmd::Dispatcher* dispatcher = nullptr;  // null: no session (tests)
  editor::EditorState* editor = nullptr;
  Grant grant;
  /// The sandboxed file system of the project (agent commands see it
  /// through the dispatcher's script file system, hook H1).
  platform::FileSystem* files = nullptr;
  CancelSignal* cancel = nullptr;
  ProgressSink* progress = nullptr;  // null: no progressToken
  Deadline deadline;
  Clock* clock = nullptr;  // null: steady_clock()
  const Limits* limits = nullptr;  // null: the defaults
  std::string client;      // clientInfo.name, in the undo step name
  std::string client_version;  // clientInfo.version, for the audit log
  std::string session_id;
  std::string request_id;  // the JSON text of the request id
  Approver* approver = nullptr;   // null: allow
  AuditSink* audit = nullptr;     // null: no audit record
  ProvenanceHook provenance;      // null: no provenance property
  PathCheck check_path;           // null: the lexical check only (provenance.hpp)
  /// The `file:///` URI of a project-relative file a tool wrote (its
  /// scratch copy in scratch mode); null: no file link is given.
  std::function<std::string(std::string_view path)> file_uri;

  /// True when the call was cancelled or its deadline passed (which is
  /// then recorded as the stop reason). Tools check it between commands.
  [[nodiscard]] bool stopped();
  /// The stop reason (StopReason::none while running).
  [[nodiscard]] StopReason stop_reason() const noexcept;
  /// Commits the call unless it was stopped first (false then): from here
  /// on a cancel or deadline is ignored, its edits are kept and its result
  /// is sent (Q-AGENT-21). Idempotent.
  [[nodiscard]] bool commit();

  /// Runs one command with origin `agent` through the dispatcher. Without
  /// a session it fails with CMD-SESSION-001; after a stop it fails with
  /// MCP-TOOL-009 (cancelled) or MCP-LIMIT-005 (deadline) and runs nothing.
  [[nodiscard]] cmd::CommandResult run(std::string name, std::vector<std::string> args = {});

  [[nodiscard]] const Limits& effective_limits() const;
  [[nodiscard]] Clock& effective_clock() const;
};

}  // namespace hefesto::mcp::tools
