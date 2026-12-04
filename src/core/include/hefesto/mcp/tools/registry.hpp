// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The transport-free tool registry shared by the MCP server and the M11
// in-app agent (capability agent-mcp-server "Tool registry shared with the
// layout agent", "Tool classes and allowlist", "Edits are named undo
// steps"; agent-architecture "Tools map to the command API"; design D4,
// D8, Q-AGENT-13).
//
// Registration refuses a tool that would be a script path: a name such as
// `eval`, `tcl` or `run_command`, a command word that evaluates Tcl or is
// refused for agents (hook H1's list), or a schema outside the D8 subset.
//
// Call path of design D8 (call()):
//   find (not registered, or a command it needs is missing in the session:
//   -32602 MCP-TOOL-001) -> `timeout_s` taken out and checked, the rest
//   validated against the input schema (-32602 MCP-TOOL-002) -> class
//   granted and tool not denied (isError MCP-TOOL-004) -> audit sink
//   writable for edit and run (isError MCP-SAFETY-004) -> approval for edit
//   and run (MCP-TOOL-005 denied, MCP-TOOL-006 timed out) -> deadline set
//   -> the tool runs, edit and run tools inside run_with_undo_step (one
//   step `MCP <tool> (<client>)`, rolled back on cancel or deadline,
//   provenance hook inside the step) -> audit record -> result. A JSON-RPC
//   error is returned as the Outcome's error, a tool failure as a result
//   with is_error. A cancelled call returns a result with is_error and
//   MCP-TOOL-009 that the server does not send.
//
// Owner: TOOLS root (m11-agent-mcp-server design D3).

#pragma once

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/mcp/json/json.hpp"
#include "hefesto/mcp/tools/call_context.hpp"
#include "hefesto/mcp/tools/descriptor.hpp"
#include "hefesto/mcp/tools/grant.hpp"
#include "hefesto/mcp/tools/tool_result.hpp"

namespace hefesto::cmd {
class CommandRegistry;
}

namespace hefesto::mcp::tools {

using ToolFn = std::function<ToolResult(CallContext& context, const Json& arguments)>;

/// The tool names that would be a script or generic-command path; never
/// registered (Q-AGENT-13).
[[nodiscard]] bool is_script_tool_name(std::string_view name) noexcept;

/// The deadline of a call of `descriptor` that starts at `now`: 30 s for
/// read and edit tools, 600 s for run tools (`limits`), lowered by the
/// arguments' `timeout_s` (Q-AGENT-21). The server arms the watchdog with
/// it before the call runs.
[[nodiscard]] Deadline call_deadline(const ToolDescriptor& descriptor, const Json& arguments, const Limits& limits,
                                     Clock::time_point now);

class Registry {
 public:
  Registry();
  ~Registry();
  Registry(const Registry&) = delete;
  Registry& operator=(const Registry&) = delete;

  /// Registers a tool. Fails (and registers nothing) for a duplicate or
  /// malformed name, a script path (see above; MCP-TOOL-008), or a schema
  /// the D8 subset does not accept (MCP-TOOL-002).
  [[nodiscard]] diag::Status add(ToolDescriptor descriptor, ToolFn fn);

  /// The registered tool named `name`, or nullptr.
  [[nodiscard]] const ToolDescriptor* find(std::string_view name) const;

  /// The tools a client sees, in name order: granted (class and deny list)
  /// and with every command registered in `commands`.
  [[nodiscard]] std::vector<const ToolDescriptor*> listed(const cmd::CommandRegistry& commands,
                                                          const Grant& grant) const;
  /// The same without the command check (sessions without a dispatcher).
  [[nodiscard]] std::vector<const ToolDescriptor*> listed(const Grant& grant) const;

  /// Every registered tool, in name order.
  [[nodiscard]] std::vector<const ToolDescriptor*> all() const;

  /// The tools/list entry of `descriptor`: name, title, description,
  /// inputSchema (with `timeout_s`), outputSchema (with `diagnostics`),
  /// annotations.
  [[nodiscard]] static Json describe(const ToolDescriptor& descriptor);

  /// The call path above.
  [[nodiscard]] diag::Outcome<ToolResult> call(std::string_view name, const Json& arguments,
                                               CallContext& context) const;

  /// The startup self-check: every registered schema (as described, with
  /// the added members) is accepted by the D8 subset.
  [[nodiscard]] diag::Status self_check() const;

 private:
  struct Entry;
  std::vector<std::unique_ptr<Entry>> entries_;  // sorted by name
};

}  // namespace hefesto::mcp::tools
