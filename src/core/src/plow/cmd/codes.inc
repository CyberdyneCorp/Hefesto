// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes PLOW-CMD-* and PLOW-LIMIT-* of the plow area, included by
// src/core/src/plow/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_PLOW_CODE("PLOW-CMD-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/plow.md with `hefesto-cli --diagnostic-codes=plow`.
//
// Owner: CMD (openspec/changes/m12-plowing design D3, D10, D12).
HEFESTO_PLOW_CODE("PLOW-CMD-001", info, "A report line of `plow`, `straighten` or `*plow techshow` on the output stream (Magic's TxPrintf), e.g. the `plow help` text or `Jog horizon set to <n> units.`.")
HEFESTO_PLOW_CODE("PLOW-CMD-002", warning, "A `plow` or `straighten` error line on the error stream (Magic's TxError): a missing, ambiguous or invalid option, a wrong argument count, no window or no edit cell; the command changes nothing.")
HEFESTO_PLOW_CODE("PLOW-LIMIT-001", error, "The plowed area would leave the usable coordinate range `[-(2^30 - 4), 2^30 - 4]`; nothing was changed (Q-LEGACY-56, both modes).")
