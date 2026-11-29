// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The maze engine's read access to the layout view (Magic's DBTreeSrTiles
// and DBTreeSrCells over mzRouteUse with the window's expansion mask). A
// use is expanded as LayoutView says (`expanded`, else its depth against
// `expansion_depth`); an unexpanded use is seen as its bounding box only.
// Uses are visited in the use index's area-search order (DBCellSrArea),
// array elements by row then column. Magic's window expansion mask is
// never zero, so the unexpanded-subcell rules always apply. Nothing here
// writes the layout.
// (Magic ref: database/DBtreesrch.c DBTreeSrTiles, DBTreeSrCells,
// DBNoTreeSrTiles)
//
// Owner: MZ.

#pragma once

#include "hefesto/db/cell.hpp"
#include "hefesto/db/geometry.hpp"
#include "hefesto/route/maze/types.hpp"
#include "hefesto/tech/types.hpp"
#include "hefesto/util/function_ref.hpp"

namespace hefesto::route::maze::detail {

/// One paint tile found by search_tiles.
struct LayoutTile {
  db::Rect root;               // the tile in root coordinates (unclipped)
  tech::TileType type = tech::kSpace;
  const db::CellDef* def = nullptr;  // the cell that holds it
  tech::PlaneId plane = 0;
  db::Rect local;              // the tile in `def` coordinates
};

/// The paint tiles of `types` overlapping `area` (root coordinates) in the
/// root cell and, unless `top_only`, every expanded use below it: each
/// cell's planes in plane order, then its uses in use and element order.
void search_tiles(const LayoutView& view, const db::Rect& area, const tech::TypeMask& types, bool top_only,
                  util::FunctionRef<void(const LayoutTile&)> visit);

/// The unexpanded uses (array elements) overlapping `area`, each with its
/// bounding box in root coordinates; expanded uses are searched below.
void search_unexpanded_uses(const LayoutView& view, const db::Rect& area,
                            util::FunctionRef<void(const db::CellUse&, const db::Rect&)> visit);

}  // namespace hefesto::route::maze::detail
