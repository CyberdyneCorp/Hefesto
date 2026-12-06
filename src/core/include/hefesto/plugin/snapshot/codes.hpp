// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The PLUGIN-SNAP-* codes of the snapshot queries (listed in
// plugin/snapshot/codes.inc and docs/diagnostics/codes/plugin.md, section
// SNAP). Owner: IO (openspec/changes/m13-plugins design D3).

#pragma once

#include <string_view>

namespace hefesto::plugin::snapshot::codes {

/// snapshot_cell_find: the snapshot holds no cell of that name.
inline constexpr std::string_view kUnknownCell = "PLUGIN-SNAP-001";
/// snapshot_paint_begin: the technology has no layer of that name.
inline constexpr std::string_view kUnknownLayer = "PLUGIN-SNAP-002";

}  // namespace hefesto::plugin::snapshot::codes
