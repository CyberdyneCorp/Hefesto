// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The diagnostic of an m10-diff-collab function declared before its
// workstream landed it (CORE-NOTIMPL-016, design D15). Retired at the
// change's exit (design D16, task 14.1): no use may remain then.
//
// Owner: SCAFFOLD (openspec/changes/m10-diff-collab design D3).

#pragma once

#include <string_view>

#include "hefesto/diag/diagnostic.hpp"

namespace hefesto::collab {

/// "not implemented yet: <what>" with CORE-NOTIMPL-016.
[[nodiscard]] diag::Diagnostic not_implemented(std::string_view what);

}  // namespace hefesto::collab
