// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes COLLAB-DIFF-* of the collab area, included by
// src/core/src/collab/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_COLLAB_CODE("COLLAB-TOPIC-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/collab.md with `hefesto-cli --diagnostic-codes=collab`.
//
// Owner: DIFF (openspec/changes/m10-diff-collab/design.md D3, D15).

HEFESTO_COLLAB_CODE("COLLAB-DIFF-001", error, "A side of `diff` cannot be found or read (no such loaded cell, file or saved file).")
HEFESTO_COLLAB_CODE("COLLAB-DIFF-002", error, "Usage error of `diff` or `hefesto-cli diff` (unknown option or scope, wrong number of sides or driver arguments); nothing is compared.")
HEFESTO_COLLAB_CODE("COLLAB-DIFF-003", info, "Console output of `diff`: the text form of the report, one line per change.")
HEFESTO_COLLAB_CODE("COLLAB-DIFF-004", error, "The diff was cancelled; nothing is reported.")
HEFESTO_COLLAB_CODE("COLLAB-DIFF-005", error, "The JSON report of `diff -json` cannot be written.")
