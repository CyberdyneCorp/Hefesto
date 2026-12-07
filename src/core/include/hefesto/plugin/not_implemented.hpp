// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The diagnostic of an m13-plugins host function or command declared before
// its workstream landed it (CORE-NOTIMPL-014, design D4). Retired at the
// change's exit (design D25): no use may remain then.
//
// Owner: SCAFFOLD (openspec/changes/m13-plugins design D3).

#pragma once

#include <string_view>

#include "hefesto/diag/diagnostic.hpp"

namespace hefesto::plugin {

/// "not implemented yet: <what>" with CORE-NOTIMPL-014.
[[nodiscard]] hefesto::diag::Diagnostic not_implemented(std::string_view what);

}  // namespace hefesto::plugin
