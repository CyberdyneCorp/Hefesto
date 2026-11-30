// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes VIEW3D-OVERLAY-* of the view3d area, included by
// src/core/src/view3d/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_VIEW3D_CODE("VIEW3D-OVERLAY-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/view3d.md with `hefesto-cli --diagnostic-codes=view3d`
// and describe the codes in its OVERLAY section.
//
// Owner: OVERLAY (P3) (openspec/changes/m10-3d-view/design.md D2/D3).
HEFESTO_VIEW3D_CODE("VIEW3D-OVERLAY-001", warning, "A capacitance overlay has no extraction data: the cell's `.ext` file cannot be read or flattened (names the file and the reason); the overlay is empty.")
HEFESTO_VIEW3D_CODE("VIEW3D-OVERLAY-002", warning, "The resistance-network overlay has no data: the cell's `.res.ext` file cannot be read (names the file and the reason); the overlay is empty.")
HEFESTO_VIEW3D_CODE("VIEW3D-OVERLAY-003", warning, "An overlay input cap was reached (`.ext` nodes or couplings past the E3 limit of 2^22 values); the excess is dropped and the overlay is incomplete.")
HEFESTO_VIEW3D_CODE("VIEW3D-OVERLAY-004", warning, "Malformed `.res.ext` records (rnode, resist or scale with missing or non-numeric fields) were skipped (gives the count).")
HEFESTO_VIEW3D_CODE("VIEW3D-OVERLAY-005", warning, "A field overlay has no data: the simulation result's edge-current feed failed, or no dataset of the quantity was handed over (names the run and the reason); the 3D view keeps drawing.")
