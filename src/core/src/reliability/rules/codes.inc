// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes REL-EMR-* of the reliability area, included by
// src/core/src/reliability/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_REL_CODE("REL-TOPIC-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/reliability.md with
// `hefesto-cli --diagnostic-codes=reliability`.
//
// Owner: RULES (openspec/changes/m10-reliability/design.md D3, D17).

HEFESTO_REL_CODE("REL-EMR-001", error, "An EM rule file is malformed JSON or has an unsupported `schema`; no rule of it is used.")
HEFESTO_REL_CODE("REL-EMR-002", error, "An EM rule file lacks a required key, has a value of the wrong type, an unknown enum value or an unknown member; no rule of it is used.")
HEFESTO_REL_CODE("REL-EMR-003", error, "An EM rule has no limit values, or a value that is not finite and positive; no rule of the file is used.")
HEFESTO_REL_CODE("REL-EMR-004", error, "The `tC` values of an EM rule are not strictly ascending; no rule of the file is used.")
HEFESTO_REL_CODE("REL-EMR-005", error, "A `perArea` EM rule has no positive `thickness`; no rule of the file is used.")
HEFESTO_REL_CODE("REL-EMR-006", error, "Two EM rules with the same type, kind, metric and direction have overlapping width ranges (both ids named); no rule of the file is used.")
HEFESTO_REL_CODE("REL-EMR-007", error, "An EM rule file has status `unavailable` but lists rules; no rule of it is used.")
HEFESTO_REL_CODE("REL-EMR-008", warning, "An EM rule names a layer type the technology does not define; only that type entry is ignored.")
HEFESTO_REL_CODE("REL-EMR-009", error, "One layer type appears in both a via rule and a contact rule; no rule of the file is used.")
HEFESTO_REL_CODE("REL-EMR-010", warning, "The analysis temperature is above an EM rule's tabulated range; its items are unchecked (once per rule per run).")
HEFESTO_REL_CODE("REL-EMR-011", warning, "A wire's width minus the rule's `widthAdjust` is not positive; the item is unchecked.")
HEFESTO_REL_CODE("REL-EMR-020", warning, "No EM rule file applies to the design's PDK; every EM item is unchecked.")
