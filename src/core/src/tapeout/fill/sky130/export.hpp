// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Internal to tapeout/fill/sky130: the session's layout as `.mag` files
// (design D6). `fillgen run` without a layout fills the window's root cell:
// its hierarchy (the fill cell and its tiles left out) is written as `.mag`
// text into the flow's TileStore, and the private sessions read it as
// generate_fill_mag.py reads a saved layout. The user's cells, files and
// flags are not touched.
//
// Owner: SKYFILL.

#pragma once

#include "hefesto/db/cell.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/fill/sky130/tile_store.hpp"

namespace hefesto::tapeout::fill::sky130_detail {

/// Writes `top` and every cell it uses (fill cells excluded) as
/// `<store folder>/<cell>.mag`; returns the top cell's file.
[[nodiscard]] diag::Outcome<platform::Path> export_hierarchy(const editor::EditorState& session,
                                                            const db::CellDef& top, TileStore& store);

}  // namespace hefesto::tapeout::fill::sky130_detail
