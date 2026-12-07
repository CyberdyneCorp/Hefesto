// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `hefesto-cli mcp --attach [--project <dir>]` (capability agent-mcp-server
// "Desktop endpoint"; Q-AGENT-9; openspec/changes/m11-agent-mcp-server design
// D14, task 11.3): the stdio bridge that lets any stdio MCP client reach a
// running desktop session. It reads the descriptors `<pid>.json` of the
// per-user socket directory, drops those whose process is gone, picks the
// one of `--project` (canonical path) or the only one, connects to its Unix
// socket, sends the token line and then copies standard input to the socket
// and the socket to standard output until either side closes.
//
// Exit status: 0 when the session or the client closed normally; 2 with one
// standard-error line when there is no session to attach to
// (MCP-ENDPOINT-005) or several and none named; 1 when the session closed
// the connection before answering (a refused token, peer or fifth client).
//
// Owner: CLI (m11-agent-mcp-server design D3).

#pragma once

#include <cstdio>
#include <filesystem>
#include <optional>

namespace hefesto::cli {

struct AttachIo {
  int in_fd = 0;    // the MCP client's messages
  int out_fd = 1;   // the session's messages
  std::FILE* err = stderr;
  /// The per-user socket directory; nullopt: platform_posix::default_socket_dir().
  std::optional<std::filesystem::path> socket_dir;
  /// Ignore SIGPIPE while bridging (the executable; tests: false).
  bool handle_signals = true;
};

/// Runs the bridge; returns the exit status.
[[nodiscard]] int run_attach(const std::optional<std::filesystem::path>& project, const AttachIo& io);

}  // namespace hefesto::cli
