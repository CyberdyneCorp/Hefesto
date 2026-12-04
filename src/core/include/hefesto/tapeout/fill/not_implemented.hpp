// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of tapeout/fill (openspec/changes/m13-tapeout-fill
// tasks.md 2.2, design D19): a command or function declared by the fill
// scaffold before its workstream implements it reports the shared M13
// tapeout code CORE-NOTIMPL-011 ("not implemented yet: <what>"). Each
// workstream replaces its stubs; none is left in tapeout/fill/ at the M13
// exit (design D20).
//
// Owner: SCAFFOLD.

#pragma once

#include <string_view>

#include "hefesto/diag/diagnostic.hpp"

namespace hefesto::tapeout::fill {

/// The CORE-NOTIMPL-011 diagnostic for `what` (e.g. "fillgen run").
[[nodiscard]] diag::Diagnostic not_implemented(std::string_view what);

}  // namespace hefesto::tapeout::fill
