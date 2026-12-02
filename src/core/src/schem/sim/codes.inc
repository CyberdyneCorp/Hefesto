// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes SCHEM-SIM-* of the schem area (schematic-simulation-integration), included by
// src/core/src/schem/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_SCHEM_CODE("SCHEM-SIM-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/schem.md with `hefesto-cli --diagnostic-codes=schem`
// and describe the codes in its SIMINT section.
//
// Owner: SIMINT (openspec/changes/m8-schematic/design.md D3).
HEFESTO_SCHEM_CODE("SCHEM-SIM-001", error, "A `.control` line of a schematic-source deck names a command that is not allowed in simulation decks (`shell`, `cd`, `load`, `source`, `codemodel`, `osdi`, `pre_osdi`, or one named only at run time).")
HEFESTO_SCHEM_CODE("SCHEM-SIM-002", warning, "A `.include` or `.lib` path of a schematic-source deck names no file in the netlist folder, the schematic's folder or the PDK store; it is kept as written.")
HEFESTO_SCHEM_CODE("SCHEM-SIM-003", warning, "A launcher's `xschem` command is not supported (or answered `not implemented yet`); it was skipped and the rest of the launcher ran.")
HEFESTO_SCHEM_CODE("SCHEM-SIM-004", error, "The testbench of a schematic circuit source could not be netlisted, so no simulation deck was built.")
HEFESTO_SCHEM_CODE("SCHEM-SIM-005", error, "The simulation job of `schematic simulate -wait` (or `xschem simulate`) did not complete.")
HEFESTO_SCHEM_CODE("SCHEM-SIM-006", error, "`xschem raw_read` could not load results, an `xschem raw` query names no loaded vector, point or dataset (or nothing is loaded), or operating-point annotation has no `op` point to show.")
HEFESTO_SCHEM_CODE("SCHEM-SIM-007", warning, "Cross-probing found no partner of a schematic or layout object in the last LVS comparison (`no layout counterpart`, `no schematic counterpart`).")
