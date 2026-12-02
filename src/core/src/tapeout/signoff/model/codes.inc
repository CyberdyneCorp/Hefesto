// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// TAPEOUT-SIGNOFF-001..099: MODEL (model/, profile/, run/), included by
// tapeout/signoff/codes.inc (openspec/changes/m13-tapeout-signoff/design.md
// D3, D4). Documented in docs/diagnostics/codes/tapeout.md "Sign-off" >
// "MODEL". No include guard: a table fragment.
//
// Owner: MODEL.

HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-001", error, "Unknown checklist profile: no generic profile, program profile or profile file has this id; no run is started.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-002", error, "A checklist profile file is larger than 4 MiB (Q-TAPEOUT-63); the profile is refused.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-003", error, "A checklist profile file is not valid JSON, or nests arrays and objects deeper than 64 levels; the profile is refused.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-004", error, "A checklist profile does not follow the profile schema (a missing or empty required field, a field of the wrong type, or an unknown enumeration value); the profile is refused.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-005", error, "A deck item of a checklist profile sets a reserved -rd variable (input, report or topcell; Q-TAPEOUT-61); the profile is refused.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-006", error, "A deck item of a checklist profile has an -rd variable name outside [A-Za-z_][A-Za-z0-9_]* or a value with a NUL or line break; the profile is refused.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-007", error, "A checklist profile repeats a check id, has a KLayout deck item without a deck path, or has a check id Hefesto does not know without external or program_name; the profile is refused.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-010", info, "not run: <id> failed. A blocking failure of the top-cell, top-name or units-origin item stops the run, so this later item was not run.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-011", warning, "The sign-off run was cancelled before this item; the run is recorded as incomplete and never counts as the current run.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-012", info, "This check is not available in this build (no evaluator or provider is registered for it); the item is not-run.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-013", error, "The sign-off input file cannot be read, so its SHA-256 (the run key) cannot be computed; no run is started.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-014", error, "The decompressed stream of a .gds.gz sign-off input is corrupt or over the gzip limits, so its decompressed SHA-256 cannot be recorded; no run is started.")
