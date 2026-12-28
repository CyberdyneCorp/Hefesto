// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes REL-EM-* of the reliability area, included by
// src/core/src/reliability/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_REL_CODE("REL-TOPIC-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/reliability.md with
// `hefesto-cli --diagnostic-codes=reliability`.
//
// Owner: EM (openspec/changes/m10-reliability/design.md D3, D17).

HEFESTO_REL_CODE("REL-EM-002", error, "The current window of an EM item has zero length but more than one sample; the run fails.")
HEFESTO_REL_CODE("REL-EM-004", warning, "Redistributed branch currents of a net do not balance within 1 % of the largest injection (once per net).")
HEFESTO_REL_CODE("REL-EM-010", error, "An electromigration violation on a group of wire items (net, layer, worst metric and ratio, bounding box).")
HEFESTO_REL_CODE("REL-EM-011", error, "An electromigration violation on a group of via or contact cuts (net, layer, worst metric and ratio, bounding box).")
HEFESTO_REL_CODE("REL-EM-020", warning, "A group of wire items is above the EM warning ratio (net, layer, worst metric and ratio, bounding box).")
HEFESTO_REL_CODE("REL-EM-021", warning, "A group of via or contact cuts is above the EM warning ratio (net, layer, worst metric and ratio, bounding box).")
