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
#include <vector>

namespace hefesto::mcp {

namespace tools {
struct CallContext;
}

using ProvenanceHook = std::function<void(tools::CallContext& context, const std::vector<std::string>& cells)>;

}  // namespace hefesto::mcp
