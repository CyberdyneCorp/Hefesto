// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of the digital area (openspec/changes/m10-digital-flow
// tasks.md 2.1, design D19): a command or function declared by the scaffold
// before its workstream implements it reports CORE-NOTIMPL-012 ("not
// implemented yet: <what>"). Each workstream replaces its stubs; none is
// left at the change's exit (tasks.md 16.3).
//
// Owner: SCAFFOLD.

#pragma once

#include <string_view>

#include "hefesto/diag/diagnostic.hpp"

namespace hefesto::digital {

/// The CORE-NOTIMPL-012 diagnostic for `what` (e.g. "digital::plan_update").
[[nodiscard]] diag::Diagnostic not_implemented(std::string_view what);

}  // namespace hefesto::digital
