// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes of the "tapeout" area (see diag/area_codes.hpp), shared by
// the four M13 tapeout changes (openspec/changes/m13-tapeout-shuttle/design.md
// D3). Each change owns one fragment, compiled in only once it exists:
//
//   tapeout/fill/codes.inc      TAPEOUT-FILLGEN-*, TAPEOUT-DENSITY-*  m13-tapeout-fill
//   tapeout/sealring/codes.inc  TAPEOUT-SEALRING-*  m13-tapeout-sealring
//   tapeout/signoff/codes.inc   TAPEOUT-SIGNOFF-*   m13-tapeout-signoff
//   tapeout/shuttle/codes.inc   TAPEOUT-SHUTTLE-*   m13-tapeout-shuttle
//
// The rows are sorted while compiling (diag/sorted_codes.hpp); each fragment
// may list its codes in any order. A fragment line reads
//   HEFESTO_TAPEOUT_CODE("TAPEOUT-SUB-001", error, "One-line summary.")
// Never renumber or reuse a code once released. After a change regenerate
// docs/diagnostics/codes/tapeout.md with `hefesto-cli --diagnostic-codes=tapeout`.
//
// Owner: shared by the four changes (created by the first to land); never edit.

#include "diag/area_codes.hpp"
#include "diag/sorted_codes.hpp"

namespace hefesto::diag::area_codes {

namespace {

using enum Severity;

#define HEFESTO_TAPEOUT_CODE(code, severity, summary) CodeInfo{code, severity, summary},

constexpr CodeInfo kRows[] = {
#if __has_include("tapeout/fill/codes.inc")
#include "tapeout/fill/codes.inc"
#endif
#if __has_include("tapeout/sealring/codes.inc")
#include "tapeout/sealring/codes.inc"
#endif
#if __has_include("tapeout/signoff/codes.inc")
#include "tapeout/signoff/codes.inc"
#endif
#if __has_include("tapeout/shuttle/codes.inc")
#include "tapeout/shuttle/codes.inc"
#endif
    CodeInfo{"", error, ""},  // end marker (an array needs one element); dropped by sorted_codes
};

#undef HEFESTO_TAPEOUT_CODE

constexpr auto kTable = sorted_codes(kRows);
static_assert(unique_codes(kTable), "a TAPEOUT- code is declared twice");

}  // namespace

std::span<const CodeInfo> tapeout() noexcept {
  return kTable;
}

}  // namespace hefesto::diag::area_codes
