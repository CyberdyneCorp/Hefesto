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
