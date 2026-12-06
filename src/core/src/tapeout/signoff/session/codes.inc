// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// TAPEOUT-SIGNOFF-250..299: the sign-off session, the Magic DRC item and
// the antenna item (session/, drc/, antenna/), included by
// tapeout/signoff/codes.inc (openspec/changes/m13-tapeout-signoff/design.md
// D3, D7, Q-TAPEOUT-57). Documented in docs/diagnostics/codes/tapeout.md
// "Sign-off" > "ENGINE". No include guard: a table fragment.
//
// Owner: ENGINE.

HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-250", error, "The pinned PDK's Magic technology file (<pdk_root>/<variant>/libs.tech/magic/<variant>.tech) is missing or does not load, so the sign-off session cannot open.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-251", error, "The input cannot be read back into the sign-off session (gds read or oasis read failed), or its top cell is not in the read-back.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-252", warning, "An item that reads the input back is not-run: no sign-off session is available (no session services in this host, no single top cell, or the session failed to open).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-253", info, "[INFO]: COUNT: <n>, the Magic DRC error count of the tt magic_drc.tcl report.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-254", error, "The Magic DRC text report (magic_drc.txt) cannot be written.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-255", warning, "The Magic DRC or antenna check was stopped because the run was cancelled; the item is not-run.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-256", info, "The technology has no DRC style drc(full); the Magic DRC item used its current style (Q-TAPEOUT-145).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-257", info, "The antenna item's summary (violation areas found), or the failure of extract all or antennacheck.")
