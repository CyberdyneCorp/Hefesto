// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes SIM-CMD-* of the sim area (simulation-command), included by
// src/core/src/sim/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_SIM_CODE("SIM-CMD-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/sim.md with `hefesto-cli --diagnostic-codes=sim`
// and describe the codes in its SIMCMD section.
//
// Owner: SIMCMD (openspec/changes/m9-lvs-simulation/design.md D3).

// M9 R4 (task 14.1).
HEFESTO_SIM_CODE("SIM-CMD-001", error, "sim usage error: missing or malformed arguments of an option.")
HEFESTO_SIM_CODE("SIM-CMD-002", error, "sim option prefix matches more than one option.")
HEFESTO_SIM_CODE("SIM-CMD-003", error, "Unknown sim option.")
HEFESTO_SIM_CODE("SIM-CMD-004", error, "Bad number in a sim argument.")
HEFESTO_SIM_CODE("SIM-CMD-005", error, "No current testbench, an unknown or existing testbench, or a bad testbench name.")
HEFESTO_SIM_CODE("SIM-CMD-006", error, "No such job, plot or vector.")
HEFESTO_SIM_CODE("SIM-CMD-007", error, "A waited-for job did not complete.")
HEFESTO_SIM_CODE("SIM-CMD-008", error, "A viewer option needs a layout or waveform window.")
HEFESTO_SIM_CODE("SIM-CMD-009", error, "Simulation engine unavailable, or an engine setting refused.")
HEFESTO_SIM_CODE("SIM-CMD-010", error, "List argument above the item limit refused.")
HEFESTO_SIM_CODE("SIM-CMD-011", error, "testbench.json cannot be written; the testbench is unchanged.")
HEFESTO_SIM_CODE("SIM-CMD-012", error, "No such run set, or a waited-for run set did not complete.")
HEFESTO_SIM_CODE("SIM-CMD-013", error, "Bad keyword value of a sim option.")
HEFESTO_SIM_CODE("SIM-CMD-014", error, "A file sim writes (deck or export) cannot be written.")
HEFESTO_SIM_CODE("SIM-CMD-015", warning, "A finished job's results could not be stored.")
HEFESTO_SIM_CODE("SIM-CMD-016", error, "sim opt is not available before M11 (simulation-optimization-hooks).")
