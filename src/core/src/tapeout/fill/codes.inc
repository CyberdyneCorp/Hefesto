// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes of fill generation and density checks (capability
// tapeout-fill-and-density; openspec/changes/m13-tapeout-fill/design.md D19),
// included by src/core/src/tapeout/codes.cpp. TAPEOUT-FILLGEN-NNN are fill
// codes and TAPEOUT-DENSITY-NNN density codes (three digits); the golden case
// ids TAPEOUT-FILL-NN and TAPEOUT-FILL-DEN-NN (two digits) are a different
// namespace. Constants: hefesto/tapeout/fill/codes.hpp. Documented in
// docs/diagnostics/codes/tapeout.md (section FILL).
//
// Owner: SCAFFOLD. Every code of design D19 is declared here so that no
// other workstream edits this file; a new code is a design change.

HEFESTO_TAPEOUT_CODE("TAPEOUT-FILLGEN-001", error, "No fill recipe for the project's PDK, or the recipe id is unknown (Q-TAPEOUT-45).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-FILLGEN-002", error, "Invalid fill recipe file (JSON, schema, unknown or missing field, type or range); the whole file is rejected.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-FILLGEN-003", error, "Fill input limit reached (Q-TAPEOUT-46): data file 1 MiB, 256 recipes, 64 layers, sizes 1 um..100 mm, halo <= tile/2, 65,536 tiles, max-shapes 50 M desktop / 10 M iPadOS, 65,536 no-fill entries, 1 MiB property values; nothing written.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-FILLGEN-004", warning, "The layout's origin is not at zero and the sky130 recipe uses the reference tile clamp (Q-TAPEOUT-4); recipe sky130-fill-extent clamps to the extent.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-FILLGEN-005", warning, "The .mag input contains vendor abstract views; implant and thick-oxide layers may be missing from the obstructions.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-FILLGEN-006", error, "Fill generation was cancelled; the previous fill is unchanged.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-FILLGEN-007", warning, "A density window stays below the rule minimum after fill (Q-TAPEOUT-52).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-FILLGEN-008", warning, "The fill is stale: the drawn geometry or the recipe changed since fill was generated (Q-TAPEOUT-48).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-FILLGEN-009", error, "A fill output file could not be written (Q-TAPEOUT-47).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-FILLGEN-010", warning, "gf180mcu difffill or polyfill is enabled; its obstructions follow the reference and DRC flags the result (Q-TAPEOUT-6).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-DENSITY-001", error, "The layout is smaller than the stepped density window (the reference's too-small text).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-DENSITY-002", error, "Invalid density rule-set file (JSON, schema, unknown or missing field, type or range); the whole file is rejected.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-DENSITY-003", info, "No density boundary layer; the top cell's FIXED_BBOX or bounding box is used.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-DENSITY-004", warning, "The IHP prBoundary and EdgeSeal boundary areas differ; prBoundary is used.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-DENSITY-005", error, "A density rule is violated.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-DENSITY-006", warning, "The unmerged area changes the verdict of a global density rule; the merged value is authoritative (Q-TAPEOUT-10).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-DENSITY-007", error, "Density input limit reached (Q-TAPEOUT-46): data file 1 MiB, 1,024 rules, sizes 1 um..100 mm, 4,194,304 windows per rule; the rule stops before any window is measured.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-DENSITY-008", info, "The result of a KLayout-defined density rule is native, not sign-off (Q-TAPEOUT-51).")
