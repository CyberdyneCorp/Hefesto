// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes REL-NET-* of the reliability area, included by
// src/core/src/reliability/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_REL_CODE("REL-TOPIC-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/reliability.md with
// `hefesto-cli --diagnostic-codes=reliability`.
//
// Owner: NETWORK (openspec/changes/m10-reliability/design.md D3, D17).

HEFESTO_REL_CODE("REL-NET-001", error, "The analysis network of a net cannot be built (no geometry at the start point, or the network construction failed); the run stops.")
