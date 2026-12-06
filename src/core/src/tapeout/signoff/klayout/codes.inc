// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// TAPEOUT-SIGNOFF-300..399: KLayout deck items (klayout/), included by
// tapeout/signoff/codes.inc (openspec/changes/m13-tapeout-signoff/design.md
// D3, D8, Q-TAPEOUT-61, -62, -63). Documented in
// docs/diagnostics/codes/tapeout.md "Sign-off" > "KLAYOUT". No include
// guard: a table fragment.
//
// Owner: KLAYOUT.

HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-301", warning, "A KLayout deck item is not-run: this platform runs no external tools, or no klayout executable was found; the check runs on desktop with KLayout or in the program's CI (P-18).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-302", info, "The klayout -v output recorded for the run (shown with deck failures).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-303", error, "A KLayout deck path is absolute or leaves the PDK variant directory, or the run has no usable top cell for the deck.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-304", warning, "A KLayout deck ran past signoff.klayout_timeout_s and was stopped; the item is not-run.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-305", warning, "A KLayout deck was stopped because the run was cancelled; the item is not-run.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-306", error, "A KLayout deck exited with a non-zero status; the item fails with the tail of its log.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-307", error, "A KLayout deck wrote no report database; the item fails with the tail of its log.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-308", info, "Summary of an imported KLayout report: violations, informational markers and categories.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-309", error, "A report sidecar (<report>.meta.json) cannot be written, or is not JSON with schema 1, input_sha256 and input_size, or is larger than 1 MiB.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-310", error, "A .lyrdb item value has a malformed point list or coordinate, or a coordinate outside the 64-bit database range; the report is refused.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-311", error, "A .lyrdb file is larger than 512 MiB (Q-TAPEOUT-63); it is refused.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-312", error, "A .lyrdb file has more than 2 000 000 items (Q-TAPEOUT-63); it is refused.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-313", error, "A .lyrdb file has more than 100 000 categories (Q-TAPEOUT-63); it is refused.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-314", error, "A KLayout deck could not be started; the item fails.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-315", info, "An attached KLayout report was accepted (matched by input hash, or matched by top cell and size).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-316", error, "An attached KLayout report was refused: its sidecar names another input and its top cell or file size differ from the input's; the reason is given.")
