// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes REL-IR-002, -003, -005, -020 of the reliability area, included by
// src/core/src/reliability/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_REL_CODE("REL-TOPIC-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/reliability.md with
// `hefesto-cli --diagnostic-codes=reliability`.
//
// Owner: SOLVER (openspec/changes/m10-reliability/design.md D3, D17).

HEFESTO_REL_CODE("REL-IR-002", error, "A resistor of the analysis network has a negative or non-finite resistance; the run fails.")
HEFESTO_REL_CODE("REL-IR-003", warning, "A connected part of a supply network has no source; its nodes are excluded (node count, load current and bounding box given).")
HEFESTO_REL_CODE("REL-IR-005", error, "The conjugate-gradient solve did not converge within 10 n iterations; the run fails.")
HEFESTO_REL_CODE("REL-IR-020", error, "The solver's memory estimate exceeds the analysis memory budget; the run fails before allocating (estimate and budget given).")
