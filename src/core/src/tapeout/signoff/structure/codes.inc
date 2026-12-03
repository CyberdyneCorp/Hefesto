// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes TAPEOUT-SIGNOFF-100..199 of the sign-off structural pass,
// included by src/core/src/tapeout/signoff/codes.inc. One line per code:
//   HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; describe the codes in the
// STRUCT subsection of docs/diagnostics/codes/tapeout.md "Sign-off".
//
// Owner: STRUCT (openspec/changes/m13-tapeout-signoff design D3).

HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-100", error, "The GDS stream is malformed for the sign-off structural pass (an element outside a structure, a missing ENDEL or ENDSTR, or no ENDLIB).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-101", error, "The input has more than 1 000 000 structures, defined or only referenced, the limit of the sign-off structural pass.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-102", error, "A structure name is longer than 65 535 bytes, the limit of the sign-off structural pass.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-103", warning, "A sign-off item has more than 100 000 offenders or messages; the rest are counted, not listed.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-104", error, "The OASIS input cannot be decoded for the sign-off structural pass.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-105", error, "The OASIS input repeats elements over more than 1 000 000 000 list-repetition instances, the limit of the sign-off structural pass.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-106", warning, "The structure hierarchy has a reference cycle; the closing reference is left out of the bounding boxes.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-107", warning, "A structure is referenced but never defined.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-108", info, "A structural item does not apply to the profile (not-applicable); the message gives the reason.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-109", info, "The top-name item is not run because the input does not have exactly one top-level structure.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-110", error, "The input does not have exactly one top-level structure.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-111", error, "The top cell name does not match the profile's top rule.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-112", error, "The top cell name does not equal the file stem the profile requires.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-113", error, "The database unit is not 0.001 user units (1e-9 m), or the input has no UNITS record.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-114", error, "The top cell's lower-left corner is not at (0, 0), or the top cell is empty.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-115", error, "Shapes outside project area: the top cell's bounding box extends past the die area.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-116", error, "Boundary layer doesn't cover project area: the top cell's bounding box is inside but not equal to the die area.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-117", error, "The top cell has no rectangle on the profile's boundary layer equal to the die area.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-118", error, "The profile's die area or wafer.space slot is not one the boundary item knows.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-120", error, "A cell name contains '#' or '/'.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-121", error, "A cell name is longer than the classic GDS limit of 32 characters.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-122", error, "A cell name appears in more than one STRNAME record.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-123", warning, "Two cells with different content have names that differ only in case.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-124", warning, "A non-PDK cell name does not carry the profile's submission prefix.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-130", error, "A BOUNDARY or BOX element has zero area.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-131", error, "A PATH element's points are all identical.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-132", error, "A vertex is not on the PDK manufacturing grid.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-133", warning, "The off-grid item is not run: the profile sets no manufacturing grid and the PDK family has no built-in one.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-140", error, "The profile requires fill and no fill cell is placed in the top cell.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-141", warning, "Fill freshness is unknown because no fill provider is registered.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-142", error, "The profile requires a seal ring and none is found on the records.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-143", info, "A record-based presence check found its fill or seal ring cell.")
