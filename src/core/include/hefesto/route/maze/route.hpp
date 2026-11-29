// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The maze-router entry point (capability router-maze "Maze router engine
// interface"; openspec/changes/m10-plot-route/design.md D4, D11, "Area
// contracts" MZ). Reentrant: every call owns its planes, heaps and arena,
// so separate sessions route in parallel (D16). The engine never modifies
// the layout.
//
// Owner: MZ.

#pragma once

#include "hefesto/db/transform.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/route/maze/types.hpp"

namespace hefesto::db {
class CellDef;
}

namespace hefesto::route::maze {

/// Routes `request` (Magic's MZInitRoute, MZAddDest, MZAddStart, MZRoute and
/// MZPaintPath into the result cell). A request without a root cell, a
/// technology or a route type fails with ROUTE-MZ-001.
[[nodiscard]] RouteResult route(const RouteRequest& request);

/// Copies the result paint into `target` through `to_target` (root to the
/// edit cell), plane by plane without image resolution, as Magic's irRoute
/// copies the result cell (DBCellCopyPaint). Recording undo and the
/// selection belong to the caller.
[[nodiscard]] diag::Status copy_result(const RouteResult& result, const tech::Technology& tech,
                                       const db::Transform& to_target, db::CellDef& target);

}  // namespace hefesto::route::maze
