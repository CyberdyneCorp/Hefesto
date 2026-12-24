// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes of fill generation and density checks (capability
// tapeout-fill-and-density; openspec/changes/m13-tapeout-fill/design.md D19),
// included by src/core/src/tapeout/codes.cpp. TAPEOUT-FILLGEN-NNN are fill
// codes and TAPEOUT-DENSITY-NNN density codes; the golden case ids
// TAPEOUT-FILL-NN and TAPEOUT-FILL-DEN-NN are a different namespace.
// Documented in docs/diagnostics/codes/tapeout.md (section FILL).
//
// Owner: SCAFFOLD (each fill workstream appends its rows here).

HEFESTO_TAPEOUT_CODE("TAPEOUT-FILLGEN-001", error, "No fill recipe for the project's PDK, or the recipe id is unknown.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-FILLGEN-002", error, "Invalid fill recipe file (JSON, schema, unknown or missing field, type or range); the whole file is rejected.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-FILLGEN-003", error, "A fill input limit was reached; nothing was written and the previous fill is unchanged.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-FILLGEN-004", warning, "The layout's origin is not at zero and the sky130 recipe uses the reference tile clamp.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-FILLGEN-005", warning, "The .mag input contains vendor abstract views; implant and thick-oxide layers may be missing.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-FILLGEN-006", error, "Fill generation was cancelled; the previous fill is unchanged.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-FILLGEN-007", warning, "A density window stays below the rule minimum after fill.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-FILLGEN-008", info, "The fill is stale: the drawn geometry or the recipe changed since fill was generated.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-FILLGEN-009", error, "A fill output file could not be written, or a step of the private fill session failed.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-FILLGEN-010", warning, "gf180mcu diffusion or poly fill is enabled; its obstructions follow the reference and DRC flags the result.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-DENSITY-001", error, "The layout is smaller than the stepped density window (the reference's too-small text).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-DENSITY-002", error, "Invalid density rule-set file (JSON, schema, unknown or missing field, type or range); the whole file is rejected.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-DENSITY-003", info, "No density boundary layer; the top cell's FIXED_BBOX or bounding box is used.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-DENSITY-004", warning, "The IHP prBoundary and EdgeSeal boundary areas differ; prBoundary is used.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-DENSITY-005", error, "A density rule is violated.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-DENSITY-006", warning, "The unmerged area changes the verdict of a global density rule; the merged value is authoritative.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-DENSITY-007", error, "A density input limit was reached; the rule stops before any window is measured.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-DENSITY-008", info, "The result of a KLayout-defined density rule is native, not sign-off.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-DENSITY-009", error, "The density check was cancelled; nothing was reported.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-DENSITY-010", error, "A density report file could not be written; the reports already written stay.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-DENSITY-011", error, "No density rule set for the project's PDK, the rule-set id is unknown, or no layout is open.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-FILLGEN-011", error, "fillgen nofill names a use that is not in the cell, or no use is named or current.")
