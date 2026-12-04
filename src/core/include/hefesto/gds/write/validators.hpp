// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Pre-write validators of `gds write` (hook H4 of
// openspec/changes/m10-digital-flow/design.md D3). prepare_write runs every
// registered validator after loading the written subtree and before any
// file is opened; the first failure refuses the write. The list is empty
// unless an area registers one (the digital block store registers the
// abstract-only block check of Q-DIGITAL-5 when a session first uses
// blocks), so writes without blocks are unchanged. Registration is
// process-wide and keyed by id (a second registration replaces the first);
// each validator decides from the session it is given.
//
// Owner: GDSW (the hook); each validator is owned by its area.

#pragma once

#include <functional>
#include <string>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::db {
class CellDef;
}
namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::gds {

using PreWriteValidator = std::function<diag::Status(editor::EditorState& editor, const db::CellDef& root)>;

/// Registers (or replaces) the validator `id`.
void register_pre_write_validator(const std::string& id, PreWriteValidator validator);
/// Removes the validator `id` (tests); a missing id is ignored.
void unregister_pre_write_validator(const std::string& id);
/// Runs the validators in id order; the first failure is returned.
[[nodiscard]] diag::Status run_pre_write_validators(editor::EditorState& editor, const db::CellDef& root);

}  // namespace hefesto::gds
