// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes REL-VIS-* of the reliability area, included by
// src/core/src/reliability/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_REL_CODE("REL-TOPIC-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/reliability.md with
// `hefesto-cli --diagnostic-codes=reliability`.
//
// Owner: VIS (openspec/changes/m10-reliability/design.md D3, D17).

HEFESTO_REL_CODE("REL-VIS-001", warning, "The reliability run shown is stale: the design, job, rule file or setup changed since it ran.")
HEFESTO_REL_CODE("REL-VIS-002", info, "There is no reliability run of the requested kind for the cell.")
HEFESTO_REL_CODE("REL-VIS-003", error, "A stored reliability run file cannot be read or is malformed; the view shows nothing from it.")
HEFESTO_REL_CODE("REL-VIS-004", info, "A cross-probe target cannot be resolved (`No <target> for <item>`); nothing changes.")
