// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `read` tools (capability agent-mcp-server "Tool catalogue"; design D9):
// session_info, list_cells, cell_info, hierarchy, list_layers, tech_rules,
// query_region, list_labels, get_selection, drc_why, drc_count. The
// functions below compute the structured views the resources of
// `hefesto://` reuse (design D11: no second implementation).
//
// Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server design D3).

#pragma once

#include <span>
#include <string>
#include <vector>

#include "hefesto/cmd/coordinates.hpp"
#include "hefesto/mcp/json/json.hpp"
#include "hefesto/tech/types.hpp"

namespace hefesto::db {
class CellDef;
}

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::mcp::tools {
class Registry;
}

namespace hefesto::mcp::read {

void register_read_tools(tools::Registry& registry);

/// Technology summary: name, version, file format, lambda and internal
/// units, planes and contacts (`hefesto://tech`).
[[nodiscard]] Json tech_summary(const editor::EditorState& editor);
/// One object per user layer: name, aliases, plane, contact (list_layers,
/// `hefesto://tech/layers`).
[[nodiscard]] Json layers_json(const editor::EditorState& editor);
/// The compiled rule table as structured rows (tech_rules,
/// `hefesto://tech/rules`); null when no DRC style is loaded.
[[nodiscard]] Json rules_json(const editor::EditorState& editor, std::span<const tech::TileType> layers = {});
/// The cell names of the session in the order of `cellname list allcells`
/// (the cell table's order, internal cells left out).
[[nodiscard]] std::vector<std::string> cell_names(const editor::EditorState& editor);
/// Bounding box, ports, label count, children and properties of `def`
/// (cell_info, `hefesto://cell/{name}`).
[[nodiscard]] Json cell_json(const editor::EditorState& editor, const db::CellDef& def,
                             const cmd::CoordinateUnits& units);
/// The distinct child cell names of `def` in instance order.
[[nodiscard]] std::vector<std::string> children_of(const db::CellDef& def);

}  // namespace hefesto::mcp::read
