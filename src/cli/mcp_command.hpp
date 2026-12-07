// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `hefesto-cli mcp` (capability agent-mcp-server "Headless stdio server",
// "Disabled by default, per-project opt-in"; Q-AGENT-7, -11, -12, -20, -28;
// openspec/changes/m11-agent-mcp-server design D13):
//
//   hefesto-cli mcp --project <dir> [--allow read,edit,run] [--scratch]
//                   [--log-level <level>] [--trust-pdk <selector>]...
//   hefesto-cli mcp enable --project <dir> [--classes <list>]
//                   [--approve-without-asking] [--acknowledge-confidential] [--yes]
//   hefesto-cli mcp disable --project <dir>
//   hefesto-cli mcp status --project <dir>
//   hefesto-cli mcp --attach [--project <dir>]     (mcp_attach.hpp)
//
// The server writes only MCP messages to standard output. Exit status 0 at
// the end of input or on SIGTERM/SIGINT, 2 when it refuses to start (one
// line on standard error naming the MCP-SAFETY code and the fixing command)
// or for a usage error, 1 for other startup failures.
//
// Owner: CLI (design D3).

#pragma once

#include <cstdio>
#include <filesystem>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/mcp/tools/grant.hpp"

namespace hefesto::cli {

/// What `hefesto-cli mcp` was asked to do.
enum class McpAction { serve, enable, disable, status };

struct McpOptions {
  McpAction action = McpAction::serve;
  std::optional<std::filesystem::path> project;  // --project <dir>
  std::optional<std::set<std::string>> allow;    // --allow read,edit,run (serve)
  bool scratch = false;                          // --scratch (serve)
  std::optional<std::string> log_level;          // --log-level <level> (serve)
  std::vector<std::string> trust_pdk;            // --trust-pdk <selector> (serve)
  std::optional<std::filesystem::path> pdk_root; // --pdk-root <dir> (serve)
  std::optional<std::set<std::string>> classes;  // --classes read,edit,run (enable)
  bool approve_without_asking = false;           // --approve-without-asking (enable)
  bool acknowledge_confidential = false;         // --acknowledge-confidential (enable)
  bool yes = false;                              // --yes (enable)
  bool attach = false;                           // --attach (the desktop bridge)
  bool show_help = false;                        // --help
};

struct McpParsed {
  McpOptions options;
  std::optional<std::string> error;  // usage error text
};

/// Parses the words after `mcp`. Never prints or exits.
[[nodiscard]] McpParsed parse_mcp_args(std::span<const std::string_view> args);

/// The tool classes of parsed `--allow`/`--classes` names.
[[nodiscard]] std::set<mcp::tools::ToolClass> to_classes(const std::set<std::string>& names);

/// The `hefesto-cli mcp --help` text.
[[nodiscard]] std::string mcp_usage_text();

/// The standard streams and user files of one `hefesto-cli mcp` run; tests
/// replace them.
struct McpIo {
  int in_fd = 0;                    // MCP input (serve)
  int out_fd = 1;                   // MCP output (serve) and enable/status text
  std::FILE* err = stderr;          // refusals, usage errors, debug
  /// The user preferences file (the user settings layer); default:
  /// <default_storage_dir>/preferences.json.
  std::optional<std::filesystem::path> preferences;
  /// Whether standard input is a terminal (enable's confirmation); default:
  /// isatty(in_fd).
  std::optional<bool> terminal;
  /// Install the SIGTERM/SIGINT handlers (the executable; tests: false).
  bool handle_signals = true;
  /// Session log directory; nullopt: no session log.
  std::optional<std::filesystem::path> log_dir;
  /// --attach: the per-user socket directory; nullopt: the default one.
  std::optional<std::filesystem::path> socket_dir;
};

/// Runs `hefesto-cli mcp <args>`; returns the exit status.
[[nodiscard]] int run_mcp(std::span<const std::string_view> args, std::FILE* err);
[[nodiscard]] int run_mcp(std::span<const std::string_view> args, const McpIo& io);

}  // namespace hefesto::cli
