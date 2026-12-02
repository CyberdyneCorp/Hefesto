// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// TAPEOUT-SIGNOFF-550..599: REPORT (report/), included by
// tapeout/signoff/codes.inc (openspec/changes/m13-tapeout-signoff/design.md
// D3, D11). Documented in docs/diagnostics/codes/tapeout.md "Sign-off" >
// "REPORT". No include guard: a table fragment.
//
// Owner: REPORT.

HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-550", error, "A sign-off run folder or report file cannot be written: creating the folder, writing the temporary file or renaming it failed; no partial report file is left.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-551", error, "A run id is empty, longer than 64 characters or has a character outside [0-9A-Za-z-] (Q-TAPEOUT-63); it is refused.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-552", error, "A results.json or latest.json file read back is larger than 256 MiB (Q-TAPEOUT-63); it is refused.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-553", error, "A results.json file read back is not valid JSON, has a schema other than 1, or has a field of the wrong type or out of its range; it is refused.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-554", error, "signoff/latest.json is not valid JSON, has a schema other than 1, or names an invalid run id; it is refused.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-555", error, "No free run id: the run folder name and its clash suffixes -2 to -999 are all taken.")
