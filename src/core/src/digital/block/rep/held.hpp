// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The full representation held while a block is shown abstract (design D6,
// D18). Block views never change (an update writes a new folder and new
// hashes), so the cell a full read built is the cell the next full read
// would build. Switching full -> abstract moves the top cell's paint planes,
// labels, elements, properties, flags and timestamp out of the cell and
// notes each use (identifier, child, transform, array, lock); switching back
// moves them in again and re-places the uses in the same order, linking
// their identifiers as the GDS reader does (DBGenerateUniqueIds after the
// structure, in the use index's order), instead of reading the GDS view and
// annotating it with the LEF view again. The subcells are not part of the
// hold: they stay loaded while the block is abstract.
//
// A hold is used only for the views it was built from (the GDS path and
// the SHA-256 of the GDS and LEF files) and only while every child it names
// is still the loaded subcell the store noted for that GDS file; otherwise
// it is dropped and the GDS view is read.
//
// Owner: IMPORT.

#pragma once

#include <string>

namespace hefesto::db {
class CellDef;
}
namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::digital {

class BlockStore;
struct BlockRecord;

namespace rep_detail {

/// The views a hold belongs to: the GDS file's path and the SHA-256 of the
/// GDS and LEF views ("" when the record has no GDS view).
[[nodiscard]] std::string held_key(const BlockRecord& record);

/// Moves the full representation shown in `top` into `record.held_full`,
/// keyed by `key`. Leaves `top` without paint, labels, elements or
/// properties; its uses are still to be removed (the cell is cleared next).
void hold_full(BlockRecord& record, db::CellDef& top, std::string key);

/// Puts the held full representation back into `top` (cleared by the
/// caller) when it was held for `key` and its subcells are still loaded;
/// true when it did. The hold is dropped either way.
[[nodiscard]] bool restore_full(editor::EditorState& editor, const BlockStore& store, BlockRecord& record,
                                db::CellDef& top, const std::string& key);

}  // namespace rep_detail
}  // namespace hefesto::digital
