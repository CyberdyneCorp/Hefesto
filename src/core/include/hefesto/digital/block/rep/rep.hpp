// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The two representations of a block (capability digital-flow-block-import
// "Abstract and full representations", "Block cell names and shared
// subcells", "Platform availability"; design D6; Q-DIGITAL-16, -17).
//   abstract  lef::read of the LEF view in creation mode into the block cell
//   full      gds::read of the GDS view with read-only vendor views, then
//             lef::read -annotate of the LEF view
// Both set HEFESTO_BLOCK on the top cell and no_edit on every cell; the top
// keeps LEFview unless the manifest's extraction is `transistor`; full cells
// carry GDS_FILE/GDS_START so `gds write` copies their bytes, and its
// subcells HEFESTO_BLOCK_OF naming the block. Before a full
// read, the GDS structure scan compares each subcell with a same-named cell
// already in the session: identical structures are shared, a differing one
// keeps this block abstract (DIGITAL-BLOCK-016). A block for another PDK is
// refused, another version of the same PDK warned (DIGITAL-BLOCK-017).
// Switching rebuilds the cell contents in place as one undo group; uses keep
// their transforms and names. Representations build the same in both
// magic-compat modes: the readers run with Magic's LEF frame (design D5).
//
// Owner: IMPORT.

#pragma once

#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/digital/block/manifest/manifest.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::digital {

struct BlockRecord;

/// On every subcell of a full representation: the name of the block it was
/// read with (the first one, for a subcell shared by identical blocks), so
/// an edit refusal (hook H3) names the block (task 4.6 open item).
inline constexpr std::string_view kBlockOfProperty = "HEFESTO_BLOCK_OF";

/// The PDK check of Q-DIGITAL-17 for a block whose manifest names `block`,
/// in a project whose technology names `project_pdk` ("" = none):
/// DIGITAL-BLOCK-017 (error) for another PDK or no project PDK; a warning
/// of the same code for another version.
[[nodiscard]] diag::Outcome<std::vector<diag::Diagnostic>> check_pdk(const PdkInfo& block,
                                                                     std::string_view project_pdk,
                                                                     std::string_view project_version);

/// Builds `record`'s cell in `want` (the full representation falls back to
/// abstract on a subcell clash). Used by the store's first load.
[[nodiscard]] diag::Status build_representation(editor::EditorState& editor, BlockRecord& record,
                                                Representation want);

/// `block representation <name> abstract|full`: switches the active
/// representation as one undo group and records it in the manifest.
[[nodiscard]] diag::Status set_representation(editor::EditorState& editor, std::string_view block,
                                              Representation representation);

/// `block extraction <name> abstract|transistor` (digital-flow-mixed-signal
/// "Extraction with blocks"; Q-DIGITAL-14, -97..99): records the manifest's
/// `extraction`. `transistor` is refused without a GDS view
/// (DIGITAL-BLOCK-004, an error here) and switches a loaded block to the
/// full representation as `block representation` does (one undo group).
/// The top cell carries LEFview (extracted as an abstract black box) unless
/// the extraction is `transistor` and the full representation is active.
/// The manifest is written before the record changes, as for the halo.
[[nodiscard]] diag::Status set_extraction(editor::EditorState& editor, std::string_view block, Extraction extraction);

}  // namespace hefesto::digital
