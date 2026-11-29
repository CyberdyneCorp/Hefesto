// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes PLOT-IO-* of the plot area, included by
// src/core/src/plot/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_PLOT_CODE("PLOT-IO-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/plot.md with `hefesto-cli --diagnostic-codes=plot`
// and describe the codes in its PLOTCMD section.
//
// Owner: PLOTCMD (openspec/changes/m10-plot-route/design.md D3).
HEFESTO_PLOT_CODE("PLOT-IO-001", error, "A plot output file cannot be created, written or renamed onto its target name (Q-MISC-53); the temporary file is removed and an existing file of that name is unchanged.")
