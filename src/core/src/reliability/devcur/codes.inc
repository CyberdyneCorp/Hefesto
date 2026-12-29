// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes REL-DEVCUR-* of the reliability area, included by
// src/core/src/reliability/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_REL_CODE("REL-TOPIC-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/reliability.md with
// `hefesto-cli --diagnostic-codes=reliability`.
//
// Owner: DEVCUR (openspec/changes/m10-reliability/design.md D3, D17).

HEFESTO_REL_CODE("REL-DEVCUR-001", error, "A device-current map is not valid JSON or does not follow its schema; nothing of it is used.")
