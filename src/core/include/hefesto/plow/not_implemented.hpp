// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The diagnostic of an m12-plowing command option or function declared
// before its workstream landed it (CORE-NOTIMPL-015, design D10). Retired at
// the change's exit (tasks.md 16.3): no use may remain then.
//
// Owner: SCAFFOLD (openspec/changes/m12-plowing design D3).

#pragma once

#include <string_view>

#include "hefesto/diag/diagnostic.hpp"

namespace hefesto::plow {

/// "not implemented yet: <what>" with CORE-NOTIMPL-015.
[[nodiscard]] hefesto::diag::Diagnostic not_implemented(std::string_view what);

}  // namespace hefesto::plow
