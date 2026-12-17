// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// TAPEOUT-SIGNOFF-400..449: providers and their fallbacks (providers/),
// included by tapeout/signoff/codes.inc (openspec/changes/
// m13-tapeout-signoff/design.md D3, D6, Q-TAPEOUT-63, -64, -92).
// Documented in docs/diagnostics/codes/tapeout.md "Sign-off" >
// "PROVIDERS". No include guard: a table fragment.
//
// Owner: PROVIDERS.

HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-401", info, "No provider is registered for this item (density, EM/IR, or LVS without a session); the item is not-run, not available in this build.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-402", info, "No LVS reference netlist is set: the LVS item is not-applicable when the profile does not require LVS, and not-run naming the setting when it does (Q-TAPEOUT-92).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-403", error, "An LVS JSON result file is larger than 256 MiB (Q-TAPEOUT-63); the LVS item is not-run.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-404", error, "An LVS JSON result file is not a JSON array of compared pairs in the lvs-reports format, or nests deeper than 64 levels; the LVS item is not-run.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-405", info, "One compared pair of the LVS result: unique match, or what differs (devices, nets, bad nets, bad elements, properties, pins).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-406", warning, "The lvs command wrote no JSON result file in the item's evidence folder; the LVS item is not-run.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-407", info, "The seal ring query (tapeout-seal-ring find_seal_ring) found the ring on the sign-off read-back: its recipe and instance; markers give the outer and inner rectangles (Q-TAPEOUT-322).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-408", info, "A density rule that fails on the sign-off read-back: its id, layer and global value or number of failing windows; markers give the failing windows (Q-TAPEOUT-323).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-409", warning, "The density check could not run on the sign-off read-back (no rule set for the PDK, a layout under the window size, a cancel); the density item is not-run with the reason (Q-TAPEOUT-323).")
