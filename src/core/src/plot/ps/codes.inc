// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes PLOT-PS-* of the plot area, included by
// src/core/src/plot/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_PLOT_CODE("PLOT-PS-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/plot.md with `hefesto-cli --diagnostic-codes=plot`
// and describe the codes in its PS section.
//
// Owner: PS (openspec/changes/m10-plot-route/design.md D3).

HEFESTO_PLOT_CODE("PLOT-PS-001", error, "Nothing to plot: the plotted area has zero width or height (Q-MISC-48); no PostScript file is written.")
HEFESTO_PLOT_CODE("PLOT-PS-002", warning, "A PostScript plot style names a colour or pattern the technology does not define (Q-MISC-50); the style is skipped for this plot.")
