// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes PLOT-PARAM-* of the plot area, included by
// src/core/src/plot/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_PLOT_CODE("PLOT-PARAM-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/plot.md with `hefesto-cli --diagnostic-codes=plot`
// and describe the codes in its PLOTCMD section.
//
// Owner: PLOTCMD (openspec/changes/m10-plot-route/design.md D3).
HEFESTO_PLOT_CODE("PLOT-PARAM-001", error, "`plot parameters` names no parameter, or a prefix of more than one; the parameter listing is printed.")
HEFESTO_PLOT_CODE("PLOT-PARAM-002", error, "A `plot parameters` value violates the parameter's constraint (Magic's message; `pnmmaxmem` 1..4194304, Q-MISC-49); the parameter is unchanged.")
