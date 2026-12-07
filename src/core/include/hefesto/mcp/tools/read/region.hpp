// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The region read tools (design D9): `query_region` (paint tiles per type,
// labels and instances intersecting a region, clipped to it, as the saved
// .mag records inside the region) and `list_labels`.
// Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server design D3).

#pragma once

#include <cstddef>
#include <limits>
#include <string>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/mcp/json/json.hpp"
#include "hefesto/mcp/tools/registry.hpp"
#include "hefesto/tech/types.hpp"

namespace hefesto::db {
class CellDef;
}

namespace hefesto::tech {
class Technology;
}

namespace hefesto::mcp::read {

/// One item of a region query.
struct RegionItem {
  std::string kind;  // "paint", "label" or "instance"
  std::string name;  // type name, label text or instance id
  db::Rect rect;     // clipped to the region (labels and instances: as stored)
};

struct RegionQuery {
  db::Rect region;
  tech::TypeMask types = tech::TypeMask::all();  // paint types wanted
  bool paint = true;
  bool labels = true;
  bool instances = true;
  /// Stop after this many items: a page needs offset + limit + 1 (the extra
  /// one tells whether a next page exists), not the whole cell (D20).
  std::size_t max_items = std::numeric_limits<std::size_t>::max();
};

/// The items of `def` intersecting `q.region`: paint per plane in plane
/// order and Magic's tile order (each type on its home plane only), then
/// labels, then instances; at most `q.max_items` of them (the first ones in
/// that order).
[[nodiscard]] std::vector<RegionItem> query(const db::CellDef& def, const tech::Technology& technology,
                                            const RegionQuery& q);

[[nodiscard]] tools::ToolResult query_region(tools::CallContext& ctx, const Json& args);
[[nodiscard]] tools::ToolResult list_labels(tools::CallContext& ctx, const Json& args);

}  // namespace hefesto::mcp::read
