// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes COLLAB-SNAP-* of the collab area, included by
// src/core/src/collab/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_COLLAB_CODE("COLLAB-TOPIC-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/collab.md with `hefesto-cli --diagnostic-codes=collab`.
//
// Owner: SNAPSHOT (openspec/changes/m10-diff-collab/design.md D3, D15).

HEFESTO_COLLAB_CODE("COLLAB-SNAP-001", error, "A compared side has a format error (cell-file-format's message); what was read before it is compared and the report says the side was read partially.")
HEFESTO_COLLAB_CODE("COLLAB-SNAP-002", warning, "A record of a compared side was skipped or a header line ignored (cell-file-format's message); reading continues.")
HEFESTO_COLLAB_CODE("COLLAB-SNAP-003", error, "The compared sides cannot be put on their common grid without overflowing 64-bit coordinates; nothing is compared.")
