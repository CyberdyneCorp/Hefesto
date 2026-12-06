// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// TAPEOUT-SIGNOFF-200..209: the XML pull reader (xml/), included by
// tapeout/signoff/codes.inc (openspec/changes/m13-tapeout-signoff/design.md
// D3, D9, Q-TAPEOUT-63). Documented in docs/diagnostics/codes/tapeout.md
// "Sign-off" > "LAYERS". No include guard: a table fragment.
//
// Owner: LAYERS.

HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-200", error, "An XML file read by sign-off (.lyp or .lyrdb) is not well-formed: an unterminated construct, a mismatched end tag, text or a second element outside the root, or a bad attribute.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-201", error, "An XML file read by sign-off declares a DTD (<!DOCTYPE); it is refused without expanding any entity (Q-TAPEOUT-63).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-202", error, "An XML file read by sign-off nests elements deeper than 64 levels (Q-TAPEOUT-63); it is refused.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-203", error, "An XML file read by sign-off is not valid UTF-8; it is refused.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-204", error, "An XML file read by sign-off uses an entity other than the five predefined ones, or an invalid character reference; it is refused.")
