// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The headless MCP server of `hefesto-cli mcp` (capability agent-mcp-server
// "Headless stdio server"; Q-AGENT-7, -18, -20, -29; design D13): the
// stdio transport and the session it serves.
//
// Owner: CLI (design D3).

#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/app/settings_stack.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/mcp/rpc/transport.hpp"
#include "hefesto/mcp/safety/optin.hpp"
#include "hefesto/platform/file_system.hpp"
#include "mcp_command.hpp"

namespace hefesto::cli {

/// The project as `hefesto-cli mcp` sees it before any session starts: its
/// canonical folder and the settings layers that decide the opt-in
/// (built-in, the user's preferences, the project file).
struct McpProject {
  std::filesystem::path folder;       // canonical
  std::filesystem::path preferences;  // the user preferences file
  app::SettingsStack settings;
  mcp::safety::OptIn optin;
  std::optional<diag::Diagnostic> optin_warning;  // a malformed record
  /// The PDK the project's hefesto.project pins (variant, family; empty
  /// without a pin), known before any session runs (Q-AGENT-63).
  std::vector<std::string> pdk_names;
  std::optional<diag::Diagnostic> pdk_mark_warning;  // a malformed pdk-confidential setting
  bool confidential = false;  // the project setting or the PDK's mark (Q-AGENT-5)
};

/// Reads the project folder, the user preferences and the project file
/// (when the folder has one); the project is confidential when a settings
/// layer says so or the user marked its pinned PDK (safety::is_confidential
/// with safety::pdk_confidential_mark). The diagnostic of a folder that does not
/// exist or a settings file that cannot be read.
[[nodiscard]] diag::Outcome<McpProject> load_mcp_project(const std::filesystem::path& folder,
                                                         const std::filesystem::path& preferences);

/// The MCP transport over two file descriptors: blocking reads of up to
/// 64 KiB (the server's LineSplitter frames them), whole-line writes retried
/// on EINTR and short writes. close_input() (async-signal-safe) wakes a
/// blocked read, which then reports end of input.
class StdioTransport final : public mcp::rpc::Transport {
 public:
  static constexpr std::size_t kReadBuffer = std::size_t{64} << 10U;

  StdioTransport(int in_fd, int out_fd);
  ~StdioTransport() override;
  StdioTransport(const StdioTransport&) = delete;
  StdioTransport& operator=(const StdioTransport&) = delete;

  [[nodiscard]] std::optional<std::string> read_chunk() override;
  void write_line(std::string_view line) override;

  /// Ends the input from any thread or a signal handler.
  void close_input() noexcept;
  /// True once close_input() was called (a signal ended the session).
  [[nodiscard]] bool input_closed() const noexcept { return closed_.load(); }

 private:
  enum class Wait : std::uint8_t { readable, again, closed };
  /// Blocks until standard input is readable or close_input() was called.
  [[nodiscard]] Wait wait_for_input() const;

  int in_fd_;
  int out_fd_;
  std::array<int, 2> wake_{-1, -1};  // self-pipe: close_input() writes, read_chunk() polls
  std::atomic<bool> closed_{false};
};

/// Runs the server for `project` until the end of input or a signal.
/// Returns the exit status (0; 2 refused to start; 1 other startup failure).
/// Done when the sandboxed script file system agent commands use is
/// installed; CMD-INTERNAL-001 otherwise (the server then exits 1 rather than
/// let agent commands reach the plain file system).
[[nodiscard]] diag::Status require_tool_sandbox(const platform::FileSystem* script_files);

[[nodiscard]] int run_mcp_server(const McpOptions& options, const McpIo& io, McpProject& project);

}  // namespace hefesto::cli
