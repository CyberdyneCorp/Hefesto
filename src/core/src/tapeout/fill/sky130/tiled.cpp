// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs (openspec/changes/m13-tapeout-fill tasks.md 2.2): each
// answers CORE-NOTIMPL-011 until SKYFILL lands (tasks.md 5.1-5.3).
//
// Owner: SKYFILL.

#include "hefesto/tapeout/fill/sky130/tiled.hpp"

#include "hefesto/tapeout/fill/not_implemented.hpp"

namespace hefesto::tapeout::fill {

std::vector<Tile> tile_grid(const db::Rect& /*extent*/, db::Coord /*tile*/, Clamp /*clamp*/) {
  return {};
}

diag::Outcome<FillResult> generate_tiled(const FillRequest& /*request*/) {
  return not_implemented("sky130 tiled fill");
}

}  // namespace hefesto::tapeout::fill
