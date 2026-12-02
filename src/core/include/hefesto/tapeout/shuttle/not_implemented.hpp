// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of tapeout/shuttle (openspec/changes/m13-tapeout-shuttle
// tasks.md 2.2): a command or function declared by the scaffold before its
// workstream implements it reports CORE-NOTIMPL-011 ("not implemented yet:
// <what>"), the not-implemented code shared by the four M13 tapeout changes
// (design D3). Each workstream replaces its stubs; no CORE-NOTIMPL-011 path
// is left in tapeout/shuttle/ at exit (design D16).
//
// Owner: SCAFFOLD.

#pragma once

#include <string_view>

#include "hefesto/diag/diagnostic.hpp"

namespace hefesto::tapeout::shuttle {

/// The CORE-NOTIMPL-011 diagnostic for `what` (e.g. "shuttle::write_zip").
[[nodiscard]] diag::Diagnostic not_implemented(std::string_view what);

}  // namespace hefesto::tapeout::shuttle
