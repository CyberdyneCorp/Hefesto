// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// TAPEOUT-SIGNOFF-500..549: the waiver store (waivers/), included by
// tapeout/signoff/codes.inc (openspec/changes/m13-tapeout-signoff/design.md
// D3, D11, Q-TAPEOUT-56, -63). Documented in
// docs/diagnostics/codes/tapeout.md "Sign-off" > "WAIVE". No include guard:
// a table fragment.
//
// Owner: WAIVE.

HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-501", error, "signoff/waivers.json is larger than 16 MiB (Q-TAPEOUT-63); it is refused.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-502", error, "signoff/waivers.json has more than 100 000 entries, or a new waiver would pass that limit (Q-TAPEOUT-63).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-503", error, "A waiver has an empty reason or one longer than 4 096 bytes; it is refused.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-504", error, "signoff/waivers.json is not JSON with schema 1 and a waivers array, an entry is malformed, or the file cannot be written.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-505", error, "A waiver is refused: the profile marks the item not waivable because the program's precheck enforces it, or the item is not in the run.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-506", error, "No waiver has this id (unwaive), or a waiver with the same id already exists.")
