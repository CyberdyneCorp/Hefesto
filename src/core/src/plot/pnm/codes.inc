// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes PLOT-PNM-* of the plot area, included by
// src/core/src/plot/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_PLOT_CODE("PLOT-PNM-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/plot.md with `hefesto-cli --diagnostic-codes=plot`
// and describe the codes in its PNM section.
//
// Owner: PNM (openspec/changes/m10-plot-route/design.md D3).
HEFESTO_PLOT_CODE("PLOT-PNM-001", warning, "`plot pnm` with a technology that has no plot section: the PNM colours are derived from the display styles (Magic's warning).")
HEFESTO_PLOT_CODE("PLOT-PNM-002", error, "The PNM plot does not fit in `pnmmaxmem` even with the largest downsampling, 2^15, or `pnmdownsample` asks for more (Q-MISC-49); nothing is written.")
HEFESTO_PLOT_CODE("PLOT-PNM-003", error, "The PNM image would have more than 65 535 pixels on a side (Q-MISC-49); nothing is written.")
HEFESTO_PLOT_CODE("PLOT-PNM-004", error, "`plot pnm` was given a pixel width of zero or less; nothing is written.")
HEFESTO_PLOT_CODE("PLOT-PNM-005", error, "A PNM colour map or display-style file of the technology plot section failed to load; `plot pnm` refuses until the next technology load.")
HEFESTO_PLOT_CODE("PLOT-PNM-006", info, "The plotted area holds no plotted paint (\"Empty region, no plot\"); nothing is written.")
HEFESTO_PLOT_CODE("PLOT-PNM-007", info, "The PNM plot needs more than `pnmmaxmem`: the downsampling is increased (three explanatory lines).")
HEFESTO_PLOT_CODE("PLOT-PNM-008", info, "The size of the PNM image being written (\"PNM image dimensions: <x> x <y>\").")
HEFESTO_PLOT_CODE("PLOT-PNM-009", info, "The PNM plot was interrupted (\" *** interrupted ***\"); the partial file is discarded.")
HEFESTO_PLOT_CODE("PLOT-PNM-010", error, "Internal: the PNM writer was called without the technology of the plotted layout; nothing is written.")
