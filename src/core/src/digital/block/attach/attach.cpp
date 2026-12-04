// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of attachments, DEF inspection and detach (tasks.md 4.6,
// 4.8 replace them).
//
// Owner: PLACE workstream (round 1).

#include "hefesto/digital/block/attach/attach.hpp"

#include "hefesto/digital/not_implemented.hpp"

namespace hefesto::digital {

std::vector<diag::Diagnostic> verify_attachments(BlockStore& /*store*/) {
  return {not_implemented("digital::verify_attachments")};
}

diag::Outcome<db::CellDef*> open_def_view(editor::EditorState& /*editor*/, std::string_view /*block*/) {
  return not_implemented("digital::open_def_view");
}

diag::Status detach(editor::EditorState& /*editor*/, std::string_view /*block*/, std::string_view /*new_name*/) {
  return not_implemented("digital::detach");
}

}  // namespace hefesto::digital
