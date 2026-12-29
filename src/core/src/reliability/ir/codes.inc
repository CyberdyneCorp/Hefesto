// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes REL-IR-001, -004, -006, -007, -010, -011 of the reliability area, included by
// src/core/src/reliability/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_REL_CODE("REL-TOPIC-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/reliability.md with
// `hefesto-cli --diagnostic-codes=reliability`.
//
// Owner: IR (openspec/changes/m10-reliability/design.md D3, D17).

HEFESTO_REL_CODE("REL-IR-001", error, "A supply of an IR-drop run has no source point; the run fails (the net is named).")
HEFESTO_REL_CODE("REL-IR-004", error, "A `sim`-sourced IR-drop run is missing device current vectors; the run fails (up to 20 devices and the total count).")
HEFESTO_REL_CODE("REL-IR-006", error, "The base job of a co-simulation preparation is not a layout-DUT transient or operating-point job; nothing is prepared.")
HEFESTO_REL_CODE("REL-IR-007", error, "A current table of an IR-drop run is malformed (not `device,current_A` rows of a name and a number); no load current is applied.")
HEFESTO_REL_CODE("REL-IR-010", warning, "A device's supply drop exceeds the budget (device, net, drop, budget and location given).")
HEFESTO_REL_CODE("REL-IR-011", info, "The summary of one supply of an IR-drop run: maximum drop and its node, mean load drop, total current, violating devices.")
