// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes REL-CMD-* of the reliability area, included by
// src/core/src/reliability/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_REL_CODE("REL-TOPIC-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/reliability.md with
// `hefesto-cli --diagnostic-codes=reliability`.
//
// Owner: IR, EM, RULES (openspec/changes/m10-reliability/design.md D3, D17).

HEFESTO_REL_CODE("REL-CMD-001", error, "A reliability command (`irdrop`, `emcheck`, `emrules`) has an unknown option or the wrong number of arguments; nothing is run.")
HEFESTO_REL_CODE("REL-CMD-002", error, "A reliability command cannot read or write a file it names, or has no technology or PDK to work with.")
HEFESTO_REL_CODE("REL-CMD-003", info, "Console output of the reliability commands (for example one `emrules show` line per rule).")
HEFESTO_REL_CODE("REL-CMD-004", error, "A reliability run (`irdrop`, `emcheck`) was cancelled; nothing is stored.")
HEFESTO_REL_CODE("REL-CMD-005", error, "A reliability run (`irdrop`, `emcheck`) was asked for while another one is in progress; nothing is started.")
