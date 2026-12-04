// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `edit` tools (capability agent-mcp-server "Tool catalogue", "Edits are
// named undo steps"; design D9): open_cell, edit_cell, new_cell, set_box,
// select, paint, erase, label, port, copy, move, delete, place_instance,
// undo, redo, save_cell. Every layout-changing call runs inside
// run_with_undo_step (one step `MCP <tool> (<client>)`, rolled back on cancel
// or deadline, Q-AGENT-18/21); undo and redo act on whole steps; save_cell
// replaces an existing file only with `overwrite` (Q-AGENT-14).
//
// Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server design D3).

#pragma once

namespace hefesto::mcp::tools {
class Registry;
}

namespace hefesto::mcp::edit {

void register_edit_tools(tools::Registry& registry);

}  // namespace hefesto::mcp::edit
