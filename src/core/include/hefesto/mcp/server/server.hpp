// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The MCP server of one connection (capability agent-mcp-server "Protocol
// version and capabilities", "Errors and diagnostic codes", "Call ordering
// and concurrency", "Cancellation, time limits and progress", "MCP input
// limits"; design D6, D7, Q-AGENT-8, -17, -21, -22, -23, -29).
//
// run() is the reader loop: it splits the transport's bytes into lines
// (LineSplitter), parses each under the limits and handles the lifecycle
// (`initialize`, `notifications/initialized`), `ping`,
// `notifications/cancelled` and `logging/setLevel` inline, so they are
// answered also while a call runs; `tools/list` is answered inline too.
// `tools/call` and `resources/*` go to the session's CallQueue and answer
// from there. Every output line is written under one mutex, so lines never
// interleave. The server never sends a request to the client and never
// writes to standard error.
//
// Methods: initialize, ping, tools/list, tools/call, resources/list,
// resources/read, resources/templates/list, logging/setLevel (and
// resources/subscribe|unsubscribe, which answer -32601 with
// CORE-NOTIMPL-013 until round 2 lands subscriptions); notifications
// notifications/initialized and notifications/cancelled. Unknown methods
// answer -32601 (MCP-PROTO-003); unknown notifications and incoming
// responses are ignored.
//
// Owner: PROTO (m11-agent-mcp-server design D3).

#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/mcp/json/json.hpp"
#include "hefesto/mcp/limits.hpp"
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

namespace rpc {
class Transport;
}
namespace tools {
class Registry;
}
class Approver;
class AuditSink;
class CallQueue;
class Clock;
class ResourceProvider;

/// The MCP logging levels (RFC 5424 names), lowest first.
enum class LogLevel : std::uint8_t { debug, info, notice, warning, error, critical, alert, emergency };

[[nodiscard]] std::string_view log_level_name(LogLevel level) noexcept;
[[nodiscard]] std::optional<LogLevel> parse_log_level(std::string_view name) noexcept;
/// error -> error, warning -> warning, info -> info, debug -> debug.
[[nodiscard]] LogLevel log_level_of(diag::Severity severity) noexcept;

/// The only protocol version the server speaks (Q-AGENT-8).
inline constexpr std::string_view kProtocolVersion = "2025-06-18";

struct ServerConfig {
  tools::Grant grant;
  bool scratch = false;                  // headless --scratch (reported in instructions)
  LogLevel level = LogLevel::warning;    // --log-level
  Limits limits;
  std::string session_id;
  std::string client_name;               // set from clientInfo.name when empty
  std::string client_version;            // clientInfo.version, for the audit log
  std::string server_version;            // serverInfo.version; empty: Hefesto's version
};

/// What the calls run against. Every member may be null (tests, fuzzing):
/// tools then run without a session and the clock is steady_clock().
struct SessionHost {
  cmd::Dispatcher* dispatcher = nullptr;
  editor::EditorState* editor = nullptr;
  platform::FileSystem* files = nullptr;  // the sandboxed file system
  Approver* approver = nullptr;           // null: allow (headless)
  ProvenanceHook provenance;
  PathCheck check_path;                   // null: the lexical check only
  std::function<std::string(std::string_view)> file_uri;  // CallContext::file_uri
  Clock* clock = nullptr;
};

/// The fixed `instructions` text of the initialize result (compiled in from
/// server/instructions.txt) with the granted classes filled in.
[[nodiscard]] std::string instructions_text(const tools::Grant& grant, bool scratch);

class Server {
 public:
  Server(ServerConfig config, tools::Registry& registry, ResourceProvider& resources, CallQueue& queue,
         AuditSink& audit);
  ~Server();
  Server(const Server&) = delete;
  Server& operator=(const Server&) = delete;

  void set_host(SessionHost host);

  /// Reads `transport` until end of input or stop(); then drops this
  /// connection's queued calls, stops its running call (no response) and
  /// returns once it has.
  void run(rpc::Transport& transport);

  /// Ends run() from another thread (SIGTERM, SIGINT, endpoint disable):
  /// the running call is stopped as at end of input.
  void stop();

  /// Sends `diagnostic` as `notifications/message` when its level is at or
  /// above the current level (diagnostics outside tool results: startup,
  /// technology load, background checks). Before run() or without an
  /// initialized client it is kept and sent after `initialize`.
  void log(const diag::Diagnostic& diagnostic);

  /// The connection's id in the call queue.
  [[nodiscard]] std::uint64_t connection() const noexcept;

 private:
  class Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace hefesto::mcp
