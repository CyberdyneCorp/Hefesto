// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `run` tools (capability agent-mcp-server "Tool catalogue"; design
// D9): drc_check (check, catchup, count, paged `listall why`; cancellable
// through the interrupt flag the call's cancel signal raises) and extract
// (`extract all`, `ext2spice` with options, the netlist inline up to 1 MiB)
// of round 1; lvs, simulate, route and the edit tool place_block (listed
// only when `block` is registered) of round 3 (tasks 13.1-13.4).
//
// Owner: TOOLS round 1; RUN-RES round 2 (openspec/changes/m11-agent-mcp-server design D3).

#pragma once

namespace hefesto::cmd {
class Value;
}
namespace hefesto::mcp::tools {
class Registry;
}

namespace hefesto::mcp::run {

void register_run_tools(tools::Registry& registry);

/// The match flag of one pair of an `lvs -list` result (lvs-reports
/// "Structured list result"): no bad nets or elements, no property errors,
/// the same net counts and device lists on both sides.
[[nodiscard]] bool lvs_pair_matches(const cmd::Value& pair);

}  // namespace hefesto::mcp::run
