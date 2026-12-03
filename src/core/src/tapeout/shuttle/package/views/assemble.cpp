// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stub (openspec/changes/m13-tapeout-shuttle tasks.md 2.2): answers
// CORE-NOTIMPL-011 until PACKAGE lands it.
//
// Owner: PACKAGE.

#include "hefesto/tapeout/shuttle/package/views/assemble.hpp"

#include "hefesto/tapeout/shuttle/not_implemented.hpp"

namespace hefesto::tapeout::shuttle {

diag::Outcome<AssemblyResult> assemble_top(const AssemblyRequest& /*request*/, editor::EditorState& /*editor*/) {
  return not_implemented("shuttle::assemble_top");
}

}  // namespace hefesto::tapeout::shuttle
