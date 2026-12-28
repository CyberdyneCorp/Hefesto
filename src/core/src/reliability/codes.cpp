// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes of the "reliability" area (see diag/area_codes.hpp),
// assembled from one fragment per workstream (openspec/changes/
// m10-reliability/design.md D3, D17):
//
//   reliability/rules/codes.inc    REL-EMR-*                     RULES
//   reliability/network/codes.inc  REL-NET-*                     NETWORK
//   reliability/solver/codes.inc   REL-IR-002/-003/-005/-020     SOLVER
//   reliability/ir/codes.inc       REL-IR-001/-004/-006/-007/-010/-011 IR
//   reliability/devcur/codes.inc   REL-DEVCUR-*                  DEVCUR
//   reliability/em/codes.inc       REL-EM-*                      EM
//   reliability/vis/codes.inc      REL-VIS-*                     VIS
//   reliability/cmd/codes.inc      REL-CMD-*                     IR, EM, RULES
//   reliability/store/codes.inc    REL-LIMIT-*, REL-STORE-*      IR
//
// The rows are sorted while compiling (diag/sorted_codes.hpp). After a
// change regenerate docs/diagnostics/codes/reliability.md with
// `hefesto-cli --diagnostic-codes=reliability`.
//
// Owner: SCAFFOLD (this file); each fragment is owned by its workstream.

#include "diag/area_codes.hpp"
#include "diag/sorted_codes.hpp"

namespace hefesto::diag::area_codes {

namespace {

using enum Severity;

#define HEFESTO_REL_CODE(code, severity, summary) CodeInfo{code, severity, summary},

constexpr CodeInfo kRows[] = {
#include "reliability/rules/codes.inc"
#include "reliability/network/codes.inc"
#include "reliability/solver/codes.inc"
#include "reliability/ir/codes.inc"
#include "reliability/devcur/codes.inc"
#include "reliability/em/codes.inc"
#include "reliability/vis/codes.inc"
#include "reliability/cmd/codes.inc"
#include "reliability/store/codes.inc"
    CodeInfo{"", error, ""},  // end marker (an array needs one element); dropped by sorted_codes
};

#undef HEFESTO_REL_CODE

constexpr auto kTable = sorted_codes(kRows);
static_assert(unique_codes(kTable), "a REL- code is declared twice");

}  // namespace

std::span<const CodeInfo> reliability() noexcept {
  return kTable;
}

}  // namespace hefesto::diag::area_codes
