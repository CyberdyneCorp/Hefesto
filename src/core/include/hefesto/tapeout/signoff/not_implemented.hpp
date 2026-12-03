// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of tapeout/signoff (openspec/changes/m13-tapeout-signoff/
// design.md D3): a command or function the sign-off scaffold declared
// before its workstream implements it reports CORE-NOTIMPL-011 ("not
// implemented yet: <what>"), the code shared by the four M13 tapeout
// changes. Each change keeps its helper in its own subdirectory (fill,
// sealring and shuttle do the same), so the shared tapeout shell is the
// same file in all four. Removed at the M13 exit with CORE-NOTIMPL-011.
//
// Owner: SCAFFOLD.

#pragma once

#include <string_view>

#include "hefesto/diag/diagnostic.hpp"

namespace hefesto::tapeout::signoff {

/// The CORE-NOTIMPL-011 diagnostic for `what` (e.g. "signoff waive").
[[nodiscard]] diag::Diagnostic not_implemented(std::string_view what);

}  // namespace hefesto::tapeout::signoff
