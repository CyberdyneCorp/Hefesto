// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes of the "collab" area (see diag/area_codes.hpp), assembled
// from one fragment per workstream (openspec/changes/m10-diff-collab/design.md
// D3, D15):
//
//   collab/snapshot/codes.inc  COLLAB-SNAP-*           SNAPSHOT
//   collab/diff/codes.inc      COLLAB-DIFF-*           DIFF
//   collab/merge/codes.inc     COLLAB-MERGE-*          MERGE
//   collab/git/codes.inc       COLLAB-GIT-*            GIT
//   collab/codes_shared.inc    COLLAB-LIMIT-*, -SYNC-* SCAFFOLD, SYNC
//
// The rows are sorted while compiling (diag/sorted_codes.hpp). Never
// renumber or reuse a code once released. After a change regenerate
// docs/diagnostics/codes/collab.md with `hefesto-cli --diagnostic-codes=collab`.
//
// Owner: SCAFFOLD (this file); each fragment is owned by its workstream.

#include <span>

#include "diag/area_codes.hpp"
#include "diag/sorted_codes.hpp"

namespace hefesto::diag::area_codes {

namespace {

using enum Severity;

#define HEFESTO_COLLAB_CODE(code, severity, summary) CodeInfo{code, severity, summary},

constexpr CodeInfo kRows[] = {
#include "collab/snapshot/codes.inc"
#include "collab/diff/codes.inc"
#include "collab/merge/codes.inc"
#include "collab/git/codes.inc"
#include "collab/codes_shared.inc"
    CodeInfo{"", error, ""},  // end marker (an array needs one element); dropped by sorted_codes
};

#undef HEFESTO_COLLAB_CODE

constexpr auto kTable = sorted_codes(kRows);
static_assert(unique_codes(kTable), "a COLLAB- code is declared twice");

}  // namespace

std::span<const CodeInfo> collab() noexcept {
  return kTable;
}

}  // namespace hefesto::diag::area_codes
