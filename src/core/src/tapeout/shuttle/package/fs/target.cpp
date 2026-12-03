// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stub (openspec/changes/m13-tapeout-shuttle tasks.md 2.2): answers
// CORE-NOTIMPL-011 until PACKAGE lands it.
//
// Owner: PACKAGE.

#include "hefesto/tapeout/shuttle/package/fs/target.hpp"

#include "hefesto/tapeout/shuttle/not_implemented.hpp"

namespace hefesto::tapeout::shuttle {

diag::Outcome<TargetKind> inspect_target(const std::filesystem::path& /*folder*/,
                                         const ProgramProfile& /*profile*/) {
  return not_implemented("shuttle::inspect_target");
}

}  // namespace hefesto::tapeout::shuttle
