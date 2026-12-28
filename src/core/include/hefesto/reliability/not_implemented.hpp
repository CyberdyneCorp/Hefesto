// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The diagnostic of an m10-reliability command or function declared before
// its workstream landed it (CORE-NOTIMPL-017, design D17). Retired at the
// change's exit (task 16.1): no use may remain then.
//
// Owner: SCAFFOLD (openspec/changes/m10-reliability design D3).

#pragma once

#include <string_view>

#include "hefesto/diag/diagnostic.hpp"

namespace hefesto::reliability {

/// "not implemented yet: <what>" with CORE-NOTIMPL-017.
[[nodiscard]] hefesto::diag::Diagnostic not_implemented(std::string_view what);

}  // namespace hefesto::reliability
