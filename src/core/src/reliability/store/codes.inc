// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes REL-LIMIT-* and REL-STORE-* of the reliability area, included by
// src/core/src/reliability/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_REL_CODE("REL-TOPIC-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/reliability.md with
// `hefesto-cli --diagnostic-codes=reliability`.
//
// Owner: IR (store) (openspec/changes/m10-reliability/design.md D3, D17).

HEFESTO_REL_CODE("REL-LIMIT-001", error, "An EM rule file is larger than 1 MiB or has more than 4 096 rules; nothing of it is used.")
HEFESTO_REL_CODE("REL-LIMIT-002", error, "A device-current map is larger than 1 MiB; nothing of it is used.")
HEFESTO_REL_CODE("REL-LIMIT-003", error, "A current table is larger than 64 MiB or has more than 1 000 000 rows; no load current is applied.")
HEFESTO_REL_CODE("REL-LIMIT-004", error, "A reliability setup file is larger than 1 MiB; it is not read.")
HEFESTO_REL_CODE("REL-LIMIT-005", error, "A `review.json` file is larger than 16 MiB; it is not read.")
HEFESTO_REL_CODE("REL-LIMIT-006", error, "An analysis network has more than 2^25 nodes or 2^25 resistors; the run fails before solving.")
HEFESTO_REL_CODE("REL-LIMIT-007", error, "A dynamic run has more than 1 000 000 time points; the run fails before solving.")
HEFESTO_REL_CODE("REL-LIMIT-008", warning, "A stored run file has more than 2^22 rows; the view reads the first 2^22 and says it is truncated.")
HEFESTO_REL_CODE("REL-STORE-001", error, "A reliability setup file is not valid JSON or does not follow its schema; it is not used.")
HEFESTO_REL_CODE("REL-STORE-002", warning, "The project folder is not writable; the reliability run is stored in app storage (the folder is named).")
HEFESTO_REL_CODE("REL-STORE-003", error, "A reliability run folder or one of its files cannot be written; the run fails.")
