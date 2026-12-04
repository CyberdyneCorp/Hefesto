// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// One agent call, one undo step (capability agent-mcp-server "Edits are
// named undo steps", "Cancellation, time limits and progress"; design D7,
// Q-AGENT-18, Q-AGENT-21). The registry wraps every `edit` and `run` call
// in it; the in-app agent uses it the same way.
//
// Located in tools/ (not tools/edit/ as the area contract says) so that the
// TOOLS root owns it and the EDIT workstream's directory stays its own
// (design D4 as-landed note).
//
// Owner: TOOLS root (m11-agent-mcp-server design D3).

#pragma once

#include <functional>
#include <string>
#include <string_view>

#include "hefesto/mcp/tools/call_context.hpp"
#include "hefesto/mcp/tools/tool_result.hpp"

namespace hefesto::mcp::tools {

/// The step name `MCP <tool> (<client>)`.
[[nodiscard]] std::string undo_step_name(std::string_view tool, std::string_view client);

/// Takes an undo mark, runs `fn`, then:
///   - when the call was cancelled or reached its deadline: reverts the
///     steps made since the mark and drops them (no redo), and returns an
///     error result with MCP-TOOL-009 or MCP-LIMIT-005;
///   - otherwise: calls the provenance hook with the result's changed cells
///     (when any) and merges every step made since the mark into one step
///     named undo_step_name(tool, context.client); a call that changed
///     nothing makes no step.
/// Without an editor it only runs `fn`.
[[nodiscard]] ToolResult run_with_undo_step(CallContext& context, std::string_view tool,
                                            const std::function<ToolResult()>& fn);

}  // namespace hefesto::mcp::tools
