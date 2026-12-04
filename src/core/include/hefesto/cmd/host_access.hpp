// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Commands that reach the host beyond files (run a process, download, change
// which PDK scripts are trusted or where PDKs live) refuse invocations that
// a script made (decision X-3; hefesto-security "Script sandbox
// enforcement"; docs/contributing/security.md findings S-01 and S-03).
//
// The origin of a command run from Tcl is `script` when the evaluation is a
// script's or a script file is on the Tcl stack, and the evaluation's own
// origin otherwise (a line typed in the console, a GUI action); see
// script/binding/dispatch.cpp. Key macros can be defined by scripts, so they
// count as scripts here, and so do the commands of an agent's tools (origin
// `agent`; capability agent-mcp-server, hook H1 of
// openspec/changes/m11-agent-mcp-server design D3).
//
// `shell` is refused for every origin, typed lines included: Hefesto runs no
// external process (X-3; user decision 2026-11-11 on finding S-01).
//
// Owner: INTEGRATION (design D2, cmd/ other files).

#pragma once

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "hefesto/cmd/command.hpp"

namespace hefesto::cmd {

/// True when a command from `origin` may run processes or change trust:
/// typed lines, GUI actions and the command line, not scripts, key macros,
/// plugins or agents. The dispatcher also gives the commands of the other
/// origins the sandboxed file system (Dispatcher::set_script_files).
[[nodiscard]] bool may_reach_host(Origin origin) noexcept;

/// What a refused command would have done.
enum class HostAccess : std::uint8_t {
  process,  // run a process or download (SCRIPT-SANDBOX-001)
  trust,    // change PDK trust or the PDK store (SCRIPT-SANDBOX-008)
};

/// The refusal of `what` (e.g. "shell: process execution") for a script
/// invocation, raised as a Tcl error whatever the strict mode; nullopt when
/// `invocation` may reach the host.
[[nodiscard]] std::optional<CommandResult> refuse_host_access(const Invocation& invocation, std::string_view what,
                                                              HostAccess access = HostAccess::process);

/// The refusal of `what` (e.g. "shell") for every origin: Hefesto runs no
/// external process (SCRIPT-SANDBOX-001), raised as a Tcl error whatever the
/// strict mode.
[[nodiscard]] CommandResult refuse_process_execution(std::string_view what);

/// The Hefesto codes of the agent refusals, declared in the mcp area's
/// table (docs/diagnostics/codes/mcp.md).
inline constexpr std::string_view kAgentPromptRefused = "MCP-TOOL-007";
inline constexpr std::string_view kAgentCommandRefused = "MCP-TOOL-008";

/// The side channels refused to origin `agent` as a second line behind the
/// tool catalogue (capability agent-mcp-server "Tool classes and allowlist";
/// m11-agent-mcp-server design D12): `shell`, `source`, `crash`, `quit`,
/// `exit`; `tech` when its first word names (or abbreviates) `load`,
/// `revert`, `locked` or `unlocked`; `pdk` except `root`, `list` and
/// `info`; `setting set`. `name` is the resolved command name.
[[nodiscard]] bool refused_for_agent(std::string_view name, const std::vector<std::string>& args);

/// A failure with MCP-TOOL-008 when `invocation` has origin `agent` and
/// refused_for_agent(); nullopt otherwise.
[[nodiscard]] std::optional<CommandResult> refuse_for_agent(const Invocation& invocation);

}  // namespace hefesto::cmd
