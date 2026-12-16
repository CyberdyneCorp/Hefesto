// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// TAPEOUT-SIGNOFF-210..249: `.lyp`, the layer item and the export-dependent
// findings (layers/), included by tapeout/signoff/codes.inc
// (openspec/changes/m13-tapeout-signoff/design.md D3, D9, Q-TAPEOUT-59,
// -60, -63). Documented in docs/diagnostics/codes/tapeout.md "Sign-off" >
// "LAYERS". No include guard: a table fragment.
//
// Owner: LAYERS.

HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-210", warning, "The PDK's layer properties file (.lyp) was not found or cannot be read, so the layer item is not-run; the message names the path looked for.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-211", error, "A .lyp file is larger than 16 MiB (Q-TAPEOUT-63); it is refused.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-212", error, "A .lyp file has more than 10 000 layer entries (Q-TAPEOUT-63); it is refused.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-220", error, "A layer/datatype or layer/texttype pair used in the input is not in the PDK's valid-layer list.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-221", error, "A layer/datatype or layer/texttype pair used in the input is on the profile's forbidden list.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-222", warning, "A Magic layout type had no GDS mapping in the active output style and was dropped on export.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-223", warning, "A cell was renamed by the gds write export that produced the input.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-224", warning, "A GDS layer of the input was not read by the active input style during the sign-off read-back.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-225", info, "An export-dependent finding is not-applicable because its source is not available (file not exported in this session, no layout loaded, or the input was not read back).")
