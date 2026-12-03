// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stub (openspec/changes/m13-tapeout-shuttle tasks.md 2.2): answers
// CORE-NOTIMPL-011 until PACKAGE lands it.
//
// Owner: PACKAGE.

#include "hefesto/tapeout/shuttle/package/fs/paths.hpp"

#include "hefesto/tapeout/shuttle/not_implemented.hpp"

namespace hefesto::tapeout::shuttle {

diag::Outcome<std::vector<PlannedFile>> expand_paths(const ProgramProfile& /*profile*/,
                                                    const Placeholders& /*values*/) {
  return not_implemented("shuttle::expand_paths");
}

}  // namespace hefesto::tapeout::shuttle
