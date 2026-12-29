// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes PLOW-TECH-* of the plow area, included by
// src/core/src/plow/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_PLOW_CODE("PLOW-TECH-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/plow.md with `hefesto-cli --diagnostic-codes=plow`.
//
// Owner: PTECH (openspec/changes/m12-plowing design D3, D5).
HEFESTO_PLOW_CODE("PLOW-TECH-001", error, "A line of the technology's `plowing` section is malformed (Magic's PlowTechLine: `Malformed line`, `Illegal keyword \"<keyword>\".`); the line is ignored and the load continues.")
HEFESTO_PLOW_CODE("PLOW-TECH-002", info, "Note (magic-compat OFF, once per session): the technology's `plowing` section marks no type fixed, covered or drag, so plowing may stretch devices (Q-LEGACY-62).")
