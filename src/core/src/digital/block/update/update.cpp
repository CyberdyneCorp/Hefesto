// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of block update (tasks.md 4.9 replaces them).
//
// Owner: IMPORT.

#include "hefesto/digital/block/update/update.hpp"

#include "hefesto/digital/not_implemented.hpp"

namespace hefesto::digital {

PinDiff diff_pins(const LefMacro& /*before*/, const LefMacro& /*after*/) {
  return {};
}

diag::Outcome<UpdatePlan> plan_update(editor::EditorState& /*editor*/, std::string_view /*block*/) {
  return not_implemented("digital::plan_update");
}

diag::Status commit_update(editor::EditorState& /*editor*/, const UpdatePlan& /*plan*/) {
  return not_implemented("digital::commit_update");
}

}  // namespace hefesto::digital
