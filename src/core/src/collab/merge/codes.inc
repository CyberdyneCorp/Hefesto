// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes COLLAB-MERGE-* of the collab area, included by
// src/core/src/collab/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_COLLAB_CODE("COLLAB-TOPIC-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/collab.md with `hefesto-cli --diagnostic-codes=collab`.
//
// Owner: MERGE (openspec/changes/m10-diff-collab/design.md D3, D15).

HEFESTO_COLLAB_CODE("COLLAB-MERGE-001", error, "The merged sides name different technologies; nothing is merged automatically and ours is kept (conflict `technology`).")
HEFESTO_COLLAB_CODE("COLLAB-MERGE-002", error, "No technology was found for the merge (project, PDK store, --tech); nothing is merged automatically and ours is kept (conflict `no-technology`).")
HEFESTO_COLLAB_CODE("COLLAB-MERGE-003", error, "The merge result or its conflict sidecar cannot be written.")
HEFESTO_COLLAB_CODE("COLLAB-MERGE-004", error, "A side of the merge cannot be read completely (format error or input limit); nothing is merged or written.")
HEFESTO_COLLAB_CODE("COLLAB-MERGE-005", error, "Usage of `hefesto-cli merge` or `hefesto-cli git setup`; nothing is written.")
HEFESTO_COLLAB_CODE("COLLAB-MERGE-006", info, "One conflict of the merge (its kind, where and box), as printed on standard error.")
HEFESTO_COLLAB_CODE("COLLAB-MERGE-007", error, "The conflict sidecar cannot be read back: not JSON of schema 1 (the resolver opens nothing).")
HEFESTO_COLLAB_CODE("COLLAB-MERGE-008", error, "`hefesto-cli git setup` cannot read or change a git file or configuration entry.")
HEFESTO_COLLAB_CODE("COLLAB-MERGE-009", error, "A conflict is still open, or the side chosen for it cannot be taken; nothing is written.")
