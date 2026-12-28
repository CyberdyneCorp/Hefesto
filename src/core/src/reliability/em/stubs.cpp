// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of reliability/em: CORE-NOTIMPL-017 until the workstream
// lands it.
//
// Owner: EM (stubs by SCAFFOLD).

#include "hefesto/reliability/em/em.hpp"

#include "hefesto/reliability/not_implemented.hpp"

namespace hefesto::reliability {

diag::Outcome<std::string> run_emcheck(const EmOptions& /*options*/, editor::EditorState& /*editor*/,
                                          CancelToken /*cancel*/) {
  return not_implemented("emcheck runs");
}

}  // namespace hefesto::reliability
