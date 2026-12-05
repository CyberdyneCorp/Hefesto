// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The provenance hook of the call path (capability agent-mcp-server "Audit
// log and provenance"; design D12): after an `edit` or `run` call changed
// cells, the runner calls it with those cells inside the call's merged undo
// step, so the `HEFESTO_agent` property SAFETY sets through the property
// commands is undone with the call. Null: no provenance (tests).
//
// Owner: PROTO (m11-agent-mcp-server design D3, D4 as landed).

#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::mcp {

namespace tools {
struct CallContext;
}

using ProvenanceHook = std::function<void(tools::CallContext& context, const std::vector<std::string>& cells)>;

/// The host's check of a path argument against the project's sandbox with
/// its links resolved (agent-mcp-server "Path sandboxing", Q-AGENT-24):
/// MCP-ARG-001 when `path` (project-relative) may not be read, or written
/// when `write`. Null: the tools' lexical check only.
using PathCheck = std::function<diag::Status(std::string_view path, bool write)>;

}  // namespace hefesto::mcp
