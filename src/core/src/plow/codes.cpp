// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes of the "plow" area (see diag/area_codes.hpp): one
// PLOW-<TOPIC>-NNN table assembled from one codes.inc per workstream
// (openspec/changes/m12-plowing design D3):
//
//   plow/tech/codes.inc     PLOW-TECH-*                 PTECH
//   plow/cmd/codes.inc      PLOW-CMD-*, PLOW-LIMIT-*    CMD
//   plow/engine/codes.inc   PLOW-LOCK-*, PLOW-SPLIT-*   ENGINE
//
// The rows are sorted while compiling (diag/sorted_codes.hpp). After a
// change regenerate docs/diagnostics/codes/plow.md with
// `hefesto-cli --diagnostic-codes=plow`.
//
// Owner: SCAFFOLD (this file); each fragment is owned by its workstream.

#include "diag/area_codes.hpp"
#include "diag/sorted_codes.hpp"

namespace hefesto::diag::area_codes {

namespace {

using enum Severity;

#define HEFESTO_PLOW_CODE(code, severity, summary) CodeInfo{code, severity, summary},

constexpr CodeInfo kRows[] = {
#include "plow/tech/codes.inc"
#include "plow/cmd/codes.inc"
#include "plow/engine/codes.inc"
    CodeInfo{"", error, ""},  // end marker (an array needs one element); dropped by sorted_codes
};

#undef HEFESTO_PLOW_CODE

constexpr auto kTable = sorted_codes(kRows);
static_assert(unique_codes(kTable), "a PLOW- code is declared twice");

}  // namespace

std::span<const CodeInfo> plow() noexcept {
  return kTable;
}

}  // namespace hefesto::diag::area_codes
