// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs (openspec/changes/m13-tapeout-fill tasks.md 2.2): each
// answers CORE-NOTIMPL-011 or its documented scaffold value until FILLCELL
// lands (tasks.md 7.1-7.2).
//
// Owner: FILLCELL.

#include "hefesto/tapeout/fill/cell/fill_cell.hpp"

#include "hefesto/tapeout/fill/not_implemented.hpp"

namespace hefesto::tapeout::fill {

diag::Status apply(editor::EditorState& /*session*/, db::CellDef& /*top*/, FillResult&& /*result*/) {
  return not_implemented("fill apply");
}

FillStatus status(const editor::EditorState& /*session*/, const db::CellDef& /*top*/) {
  return FillStatus::none;
}

Digest fill_digest(const editor::EditorState& /*session*/, const db::CellDef& /*top*/) {
  return {};
}

}  // namespace hefesto::tapeout::fill
