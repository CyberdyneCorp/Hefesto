// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stub (openspec/changes/m13-tapeout-shuttle tasks.md 2.2): answers
// CORE-NOTIMPL-011 until PACKAGE lands it.
//
// Owner: PACKAGE.

#include "hefesto/tapeout/shuttle/package/validate/readiness.hpp"

#include "hefesto/tapeout/shuttle/not_implemented.hpp"

namespace hefesto::tapeout::shuttle {

diag::Outcome<Readiness> build_readiness(const ProgramProfile& /*profile*/, const ValidationReport& /*validation*/,
                                         const SignoffSummary& /*signoff*/, bool /*draft*/, bool /*written*/) {
  return not_implemented("shuttle::build_readiness");
}

}  // namespace hefesto::tapeout::shuttle
