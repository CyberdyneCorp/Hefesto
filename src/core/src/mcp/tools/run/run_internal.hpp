// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Private: the run tools of round 3 (tasks 13.1-13.4), one file each, and
// what they share with round 1's drc_check and extract.
//
// Owner: RUN-RES (m11-agent-mcp-server round 2).

#pragma once

#include <string>

#include "hefesto/mcp/json/json.hpp"
#include "hefesto/mcp/tools/call_context.hpp"
#include "hefesto/mcp/tools/tool_result.hpp"

namespace hefesto::mcp::run::detail {

/// Reports `step` of `total` with `message` when the call has a progress sink.
void progress(tools::CallContext& ctx, double step, double total, const char* message);

/// Puts the text file `path` a command wrote in the project into `r`: inline
/// up to `max` bytes (cut at a UTF-8 boundary with an MCP-LIMIT-008
/// warning naming `what`, then a resource link to the file), and its size
/// and cut flag in the structured content under `bytes` and `truncated`.
/// False (and an error result in `r`) when the file cannot be read.
bool attach_file_text(tools::CallContext& ctx, tools::ToolResult& r, const std::string& path, std::size_t max,
                      const char* what);

/// lvs: `lvs -layout <cell> {<netlist> <cell>} [<setup>] [-blackbox] -list`; the
/// summary is recorded for hefesto://lvs/<cell> (task 13.1).
[[nodiscard]] tools::ToolResult lvs(tools::CallContext& ctx, const Json& args);

/// simulate: a `sim` testbench, `sim run -wait`, `sim export` as CSV, `sim
/// measure` (task 13.2).
[[nodiscard]] tools::ToolResult simulate(tools::CallContext& ctx, const Json& args);

/// route: `iroute route` (task 13.3).
[[nodiscard]] tools::ToolResult route(tools::CallContext& ctx, const Json& args);

/// place_block: `block place` (task 13.4).
[[nodiscard]] tools::ToolResult place_block(tools::CallContext& ctx, const Json& args);

}  // namespace hefesto::mcp::run::detail
