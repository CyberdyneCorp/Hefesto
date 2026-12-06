// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes SIM-MEAS-* of the sim area (simulation-measurements-and-statistics), included by
// src/core/src/sim/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_SIM_CODE("SIM-MEAS-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/sim.md with `hefesto-cli --diagnostic-codes=sim`
// and describe the codes in its SIMMEAS section.
//
// Owner: SIMMEAS (openspec/changes/m9-lvs-simulation/design.md D3).
HEFESTO_SIM_CODE("SIM-MEAS-001", error, "Invalid measurement definition.")
HEFESTO_SIM_CODE("SIM-MEAS-002", error, "Measurement expression names an unknown measurement or dimension.")
HEFESTO_SIM_CODE("SIM-MEAS-003", error, "Circular reference between expression measurements.")
HEFESTO_SIM_CODE("SIM-MEAS-004", error, "Measurement expression syntax error.")
HEFESTO_SIM_CODE("SIM-MEAS-005", warning, "ngspice measure form not supported; computed by ngspice only.")
HEFESTO_SIM_CODE("SIM-MEAS-006", error, "Invalid specification or statistics argument.")
HEFESTO_SIM_CODE("SIM-MEAS-007", error, "Unknown measurement, specification, run set or column.")
HEFESTO_SIM_CODE("SIM-MEAS-008", warning, "Hefesto and ngspice measure values differ by more than the tolerance.")
HEFESTO_SIM_CODE("SIM-MEAS-009", error, "Result export cannot be written.")
HEFESTO_SIM_CODE("SIM-MEAS-010", error, "Measurement input above a crafted-input limit.")
