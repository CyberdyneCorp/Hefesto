// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `run` tools of round 1 (capability agent-mcp-server "Tool catalogue";
// design D9): drc_check (check, catchup, count, paged `listall why`;
// cancellable through the interrupt flag the call's cancel signal raises)
// and extract (`extract all`, `ext2spice` with options, the netlist inline
// up to 1 MiB). LVS, simulation, routing and block placement are round 3.
//
// Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server design D3).

#pragma once

namespace hefesto::mcp::tools {
class Registry;
}

namespace hefesto::mcp::run {

void register_run_tools(tools::Registry& registry);

}  // namespace hefesto::mcp::run
