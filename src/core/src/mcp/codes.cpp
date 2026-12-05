// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes of the "mcp" area (see diag/area_codes.hpp): every
// MCP-* code of openspec/changes/m11-agent-mcp-server/design.md D18, listed
// once in mcp/codes.inc by SCAFFOLD. Workstreams use the constants of
// hefesto/mcp/codes.hpp and never edit the table. The rows are sorted while
// compiling (diag/sorted_codes.hpp). After a change regenerate
// docs/diagnostics/codes/mcp.md with `hefesto-cli --diagnostic-codes=mcp`.
//
// Owner: SCAFFOLD (m11-agent-mcp-server design D3).

#include "diag/area_codes.hpp"
#include "diag/sorted_codes.hpp"

namespace hefesto::diag::area_codes {

namespace {

using enum Severity;

#define HEFESTO_MCP_CODE(code, severity, summary) CodeInfo{code, severity, summary},

constexpr CodeInfo kRows[] = {
#include "mcp/codes.inc"
    CodeInfo{"", error, ""},  // end marker (an array needs one element); dropped by sorted_codes
};

#undef HEFESTO_MCP_CODE

constexpr auto kTable = sorted_codes(kRows);
static_assert(unique_codes(kTable), "an MCP- code is declared twice");

}  // namespace

std::span<const CodeInfo> mcp() noexcept {
  return kTable;
}

}  // namespace hefesto::diag::area_codes
