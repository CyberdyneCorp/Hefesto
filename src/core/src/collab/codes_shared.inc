// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes COLLAB-LIMIT-* ("Diff and merge input limits",
// Q-COLLAB-21, design D13) and COLLAB-SYNC-* (design D10; the platform file
// versions and hook C1), included by src/core/src/collab/codes.cpp.
//
// Owner: SCAFFOLD (LIMIT), SYNC (SYNC).

HEFESTO_COLLAB_CODE("COLLAB-LIMIT-001", error, "A side has more than 2^22 rectangles in one cell (also after flattening); nothing past the limit is read.")
HEFESTO_COLLAB_CODE("COLLAB-LIMIT-002", warning, "A cell has more than 2^20 changes in one category; the report lists the first 2^20 and is marked truncated.")
HEFESTO_COLLAB_CODE("COLLAB-LIMIT-003", warning, "A cell has more than 2^20 difference regions; the first 2^20 in reading order are listed and the report is marked truncated.")
HEFESTO_COLLAB_CODE("COLLAB-LIMIT-004", warning, "A hier or flat diff reaches more than 65536 cells; the rest are not read and the report is marked truncated.")
HEFESTO_COLLAB_CODE("COLLAB-LIMIT-005", error, "A conflict sidecar is larger than 16 MiB; it is not read.")
HEFESTO_COLLAB_CODE("COLLAB-LIMIT-006", error, "One git call wrote more than 256 MiB; it was stopped.")
HEFESTO_COLLAB_CODE("COLLAB-LIMIT-007", error, "One git call ran longer than 30 s; it was stopped.")
HEFESTO_COLLAB_CODE("COLLAB-SYNC-001", error, "The cell's file changed on disk since it was loaded; it was not written (Reload, Keep mine or Compare).")
HEFESTO_COLLAB_CODE("COLLAB-SYNC-002", error, "A conflict version of the cell's file cannot be read.")
HEFESTO_COLLAB_CODE("COLLAB-SYNC-003", error, "The file a conflict resolution or Keep mine would replace cannot be backed up; nothing is written.")
HEFESTO_COLLAB_CODE("COLLAB-SYNC-004", info, "Where the file that Keep mine replaced is kept.")
