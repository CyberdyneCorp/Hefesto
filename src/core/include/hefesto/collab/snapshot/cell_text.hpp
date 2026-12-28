// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The in-memory writer path for sides that are not files (capability
// hefesto-collaboration-and-diff "Structural layout diff", sides; Q-COLLAB-2;
// openspec/changes/m10-diff-collab design D4): a loaded cell's edit state,
// or a layout read into a comparison session, is written to cell-file text
// by Hefesto's writer with magic-compat ON and then read by read_snapshot().
// This is the only snapshot file that sees the database; the reader never
// does.
//
// Owner: SNAPSHOT.

#pragma once

#include <string>

#include "hefesto/cell/mag_io.hpp"
#include "hefesto/db/cell.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::collab {

/// `def` as cell-file text, written with `ctx` but magic-compat ON whatever
/// `ctx` says (Q-COLLAB-13). Nothing is written to disk and nothing in
/// `def` changes.
[[nodiscard]] std::string write_cell_text(const cell::CellIoContext& ctx, const db::CellDef& def);

/// The same with a context built on `editor`'s technology, grid, fonts and
/// cell table (a memory file system: nothing is read or written).
[[nodiscard]] std::string write_cell_text(editor::EditorState& editor, const db::CellDef& def);

}  // namespace hefesto::collab
