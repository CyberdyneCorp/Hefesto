// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of reliability/ir: CORE-NOTIMPL-017 until the workstream
// lands it.
//
// Owner: IR (stubs by SCAFFOLD).

#include "hefesto/reliability/ir/ir.hpp"

#include "hefesto/reliability/not_implemented.hpp"

namespace hefesto::reliability {

diag::Outcome<std::string> run_irdrop(const IrOptions& /*options*/, editor::EditorState& /*editor*/,
                                         CancelToken /*cancel*/) {
  return not_implemented("irdrop runs");
}

}  // namespace hefesto::reliability
