// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// TAPEOUT-SEALRING-* codes (capability tapeout-seal-ring;
// openspec/changes/m13-tapeout-sealring/design.md D9), included by
// tapeout/codes.cpp. The message texts are listed in
// docs/diagnostics/codes/tapeout.md, section SEALRING.
// Owner: m13-tapeout-sealring (SCAFFOLD; texts by CMD).

HEFESTO_TAPEOUT_CODE("TAPEOUT-SEALRING-001", error, "`sealring` usage error: an unknown subcommand or option, an option that does not apply to the recipe, or a missing or extra argument; nothing is written.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SEALRING-002", error, "Unknown seal ring recipe for the loaded technology, or the technology has no seal ring recipe; nothing is written.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SEALRING-003", error, "A seal ring size is not a positive finite decimal with at most 6 fractional digits and 32 characters, or is below the recipe's minimum (stated); nothing is written.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SEALRING-004", warning, "The sky130 half and full sizes disagree (dwidth != 2*swidth or dheight != 2*sheight), with or without `-exact`: the mirrored quadrants are misaligned by 5 nm, as the reference generator's (Q-TAPEOUT-12, -71).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SEALRING-010", error, "A seal ring template or technology file of the pinned PDK is missing (named); nothing is written (Q-TAPEOUT-35).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SEALRING-011", error, "The IHP seal ring scripts are missing or differ from the checked digests and PDK scripts may not run here; nothing is written (Q-TAPEOUT-36).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SEALRING-020", error, "A seal ring output file exists and `-force` was not given (named); nothing is written (Q-TAPEOUT-39).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SEALRING-021", error, "Cell `<top>_sealed` exists and `-force` was not given; the chip is not wrapped (Q-TAPEOUT-39).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SEALRING-030", error, "The current program profile supplies its own seal ring (named); no ring is generated or wrapped.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SEALRING-040", error, "A seal ring input limit is exceeded (named: die side 50 000 um, separation 0..1000 um, 4 MiB per file, 64 MiB per ring); nothing is written (Q-TAPEOUT-41).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SEALRING-050", error, "A seal ring output file cannot be written (named), or the private generation session failed (its code and text kept); the files not yet written are left unchanged.")
