// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// sky130 tiled fill (capability tapeout-fill-and-density "sky130 tiled fill
// generation", "sky130 wafflefill style semantics"; Q-TAPEOUT-4, -9, -47;
// design D6 and "Area contracts" SKYFILL). Scaffold declarations: the
// definitions answer CORE-NOTIMPL-011 (tile_grid: no tiles) until SKYFILL
// lands.
//
// Owner: SKYFILL.

#pragma once

#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/fill/fill.hpp"

namespace hefesto::tapeout::fill {

/// One tile of the reference loop: its indices, the COMMENT box
/// (xlo, ylo, xhi, yhi after the clamp) and the unclipped FIXED_BBOX.
struct Tile {
  int x = 0;
  int y = 0;
  db::Rect comment;
  db::Rect fixed_bbox;
  friend bool operator==(const Tile&, const Tile&) = default;
};

/// The tiles of `extent` in the reference order (y outer, x inner), with
/// the clamp `clamp`. Pure. Scaffold: returns no tiles.
[[nodiscard]] std::vector<Tile> tile_grid(const db::Rect& extent, db::Coord tile, Clamp clamp);

/// The magic-tiled-style flow (generate_fill.py).
[[nodiscard]] diag::Outcome<FillResult> generate_tiled(const FillRequest& request);

}  // namespace hefesto::tapeout::fill
