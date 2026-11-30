// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes PLOT-CMD-* of the plot area, included by
// src/core/src/plot/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_PLOT_CODE("PLOT-CMD-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/plot.md with `hefesto-cli --diagnostic-codes=plot`
// and describe the codes in its PLOTCMD section.
//
// Owner: PLOTCMD (openspec/changes/m10-plot-route/design.md D3).

HEFESTO_PLOT_CODE("PLOT-CMD-001", error, "A `plot` option is unknown or ambiguous, has the wrong number of arguments, or `plot pnm` has a non-integer width (Magic's usage text); nothing is plotted.")
HEFESTO_PLOT_CODE("PLOT-CMD-002", error, "No layout window to plot: the pointer is over no layout window and there is not exactly one.")
HEFESTO_PLOT_CODE("PLOT-CMD-003", info, "Console output of the `plot` command: the option list, the parameter listing and the writers' progress lines.")
HEFESTO_PLOT_CODE("PLOT-CMD-004", error, "The plot output file cannot be created (Magic's \"Couldn't write PS file\" or \"Could not open file\" text).")
