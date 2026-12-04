// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The diagnostic of an m11-agent-mcp-server function declared before its
// workstream landed it (CORE-NOTIMPL-013, design D18). Retired at the
// change's exit (tasks.md 20.1): no use may remain then.
//
// Owner: SCAFFOLD (m11-agent-mcp-server design D3).

#pragma once

#include <string>
#include <string_view>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/mcp/codes.hpp"

namespace hefesto::mcp {

/// "Not implemented yet: <what>" with CORE-NOTIMPL-013.
[[nodiscard]] inline diag::Diagnostic not_implemented(std::string_view what) {
  return diag::make(codes::kNotImplemented, "Not implemented yet: " + std::string{what});
}

}  // namespace hefesto::mcp
