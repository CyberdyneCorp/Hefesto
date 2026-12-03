// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs (openspec/changes/m13-tapeout-fill tasks.md 2.2): each
// answers CORE-NOTIMPL-011 until FILLCELL lands (tasks.md 7.3).
//
// Owner: FILLCELL.

#include "hefesto/tapeout/fill/obstruct/obstruct.hpp"

#include "hefesto/tapeout/fill/not_implemented.hpp"

namespace hefesto::tapeout::fill {

diag::Outcome<Obstructions> collect_obstructions(const FillRequest& /*request*/) {
  return not_implemented("fill obstructions");
}

std::vector<std::string> nofill_uses(const db::CellDef& /*parent*/) {
  return {};
}

diag::Status set_nofill(editor::EditorState& /*session*/, db::CellDef& /*parent*/, std::string_view /*use*/,
                        bool /*on*/) {
  return not_implemented("fillgen nofill");
}

}  // namespace hefesto::tapeout::fill
