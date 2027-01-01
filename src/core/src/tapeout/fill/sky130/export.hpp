// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Internal to tapeout/fill/sky130: the session's layout as a file the flow
// reads (design D6). The hierarchy of the cell to fill (the fill cell and its
// tiles left out) is written as `.mag` text into the flow's TileStore. An
// edited `.mag` layout is read from there as generate_fill_mag.py reads a
// saved one; every other session layout is written as GDS from a private
// session first and read as generate_fill.py reads a stream (Q-TAPEOUT-346).
// The user's cells, files and flags are not touched.
//
// Owner: SKYFILL.

#pragma once

#include <vector>

#include "hefesto/db/cell.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/fill/api.hpp"
#include "hefesto/tapeout/fill/sky130/tile_store.hpp"

namespace hefesto::tapeout::fill::sky130_detail {

/// Writes `top` and every cell it uses (fill cells excluded) as
/// `<store folder>/<cell>.mag`; returns the files, the top cell's first.
[[nodiscard]] diag::Outcome<std::vector<platform::Path>> export_hierarchy(const editor::EditorState& session,
                                                                         const db::CellDef& top, TileStore& store);

/// Writes the same hierarchy as `<store folder>/<top>.gds`, with the default
/// output style of the session's technology (`gds write` in a private
/// session; the `.mag` files are removed again); returns that file.
[[nodiscard]] diag::Outcome<platform::Path> export_stream(const FillRequest& request, TileStore& store);

}  // namespace hefesto::tapeout::fill::sky130_detail
