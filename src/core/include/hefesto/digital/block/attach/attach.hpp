// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Attached views, DEF inspection and detach (capability
// digital-flow-block-import "Attached views", "DEF view inspection",
// "Read-only block cells"; design D6; tasks.md 4.6, 4.8).
//   verify_attachments  SHA-256 of every attachment against the manifest at
//                       project open (off the UI thread); a mismatch is a
//                       warning DIGITAL-BLOCK-009 naming the file, and the
//                       block still loads
//   open_def_view       the read-only inspection cell `<name>__def` read with
//                       def::read and net annotation, never written to GDS
//   detach              an editable copy of the block under a new name; the
//                       block stays read-only and unchanged
//
// Owner: PLACE workstream (tasks 4.6, 4.8 of round 1); SCAFFOLD declared the
// contract.

#pragma once

#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::db {
class CellDef;
}
namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::digital {

class BlockStore;

[[nodiscard]] std::vector<diag::Diagnostic> verify_attachments(BlockStore& store);
[[nodiscard]] diag::Outcome<db::CellDef*> open_def_view(editor::EditorState& editor, std::string_view block);
[[nodiscard]] diag::Status detach(editor::EditorState& editor, std::string_view block, std::string_view new_name);

}  // namespace hefesto::digital
