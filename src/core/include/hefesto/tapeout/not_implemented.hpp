// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of the tapeout area (openspec/changes/m13-tapeout-shuttle/
// design.md D3, m13-tapeout-signoff/design.md D3): a command or function
// declared by an M13 tapeout scaffold before its workstream implements it
// reports CORE-NOTIMPL-011 ("not implemented yet: <what>"). Shared by the
// four tapeout changes; the last of them retires the header and the code at
// the M13 exit.
//
// Owner: the first tapeout SCAFFOLD to merge (m13-tapeout-signoff).

#pragma once

#include <string_view>

#include "hefesto/diag/diagnostic.hpp"

namespace hefesto::tapeout {

/// The CORE-NOTIMPL-011 diagnostic for `what` (e.g. "signoff waive").
[[nodiscard]] diag::Diagnostic not_implemented(std::string_view what);

}  // namespace hefesto::tapeout
