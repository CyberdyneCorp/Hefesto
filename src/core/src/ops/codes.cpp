// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes of the "ops" area (see diag/area_codes.hpp;
// openspec/changes/m13-operations design D3). Each module owns one fragment,
// compiled in only once it exists:
//
//   ops/consent/codes.inc    OPS-CONSENT-*    CONSENT
//   ops/crash/codes.inc      OPS-CRASH-*      CRASH
//   ops/telemetry/codes.inc  OPS-TELEMETRY-*  TELEMETRY
//   ops/update/codes.inc     OPS-UPDATE-*     UPDATE
//   ops/sysreq/codes.inc     OPS-SYSREQ-*     SYSREQ
//   ops/net/codes.inc        OPS-NET-*        NET
//   ops/project/codes.inc    OPS-PROJECT-*    PROJECT
//   ops/templates/codes.inc  OPS-TEMPLATE-*   PROJECT
//   ops/tutorial/codes.inc   OPS-TUTORIAL-*   TUTORIAL
//   ops/help/codes.inc       OPS-HELP-*       HELP
//
// The rows are sorted while compiling (diag/sorted_codes.hpp); each fragment
// may list its codes in any order. A fragment line reads
//   HEFESTO_OPS_CODE("OPS-SUB-001", error, "One-line summary.")
// Never renumber or reuse a code once released. After a change regenerate
// docs/diagnostics/codes/ops.md with `hefesto-cli --diagnostic-codes=ops`.
//
// Owner: SCAFFOLD (this file and OPS-NOTIMPL-001); never edit for new codes.

#include "diag/area_codes.hpp"
#include "diag/sorted_codes.hpp"

namespace hefesto::diag::area_codes {

namespace {

using enum Severity;

#define HEFESTO_OPS_CODE(code, severity, summary) CodeInfo{code, severity, summary},

constexpr CodeInfo kRows[] = {
    HEFESTO_OPS_CODE("OPS-NOTIMPL-001", error,
                     "Not implemented yet: an operations command, command-line flag or function declared by the "
                     "m13-operations scaffold before its workstream landed it (retired at the change's exit).")
#if __has_include("ops/consent/codes.inc")
#include "ops/consent/codes.inc"
#endif
#if __has_include("ops/crash/codes.inc")
#include "ops/crash/codes.inc"
#endif
#if __has_include("ops/telemetry/codes.inc")
#include "ops/telemetry/codes.inc"
#endif
#if __has_include("ops/update/codes.inc")
#include "ops/update/codes.inc"
#endif
#if __has_include("ops/sysreq/codes.inc")
#include "ops/sysreq/codes.inc"
#endif
#if __has_include("ops/net/codes.inc")
#include "ops/net/codes.inc"
#endif
#if __has_include("ops/project/codes.inc")
#include "ops/project/codes.inc"
#endif
#if __has_include("ops/templates/codes.inc")
#include "ops/templates/codes.inc"
#endif
#if __has_include("ops/tutorial/codes.inc")
#include "ops/tutorial/codes.inc"
#endif
#if __has_include("ops/help/codes.inc")
#include "ops/help/codes.inc"
#endif
    CodeInfo{"", error, ""},  // end marker; dropped by sorted_codes
};

#undef HEFESTO_OPS_CODE

constexpr auto kTable = sorted_codes(kRows);
static_assert(unique_codes(kTable), "an OPS- code is declared twice");

}  // namespace

std::span<const CodeInfo> ops() noexcept {
  return kTable;
}

}  // namespace hefesto::diag::area_codes
