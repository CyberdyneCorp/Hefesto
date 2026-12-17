// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// TAPEOUT-SIGNOFF-600..649: the `signoff` command and `hefesto-cli
// --signoff` (cmd/), included by tapeout/signoff/codes.inc
// (openspec/changes/m13-tapeout-signoff/design.md D3, Q-TAPEOUT-63, -67,
// -191, -197). Documented in docs/diagnostics/codes/tapeout.md "Sign-off" >
// "CMD". No include guard: a table fragment.
//
// Owner: CMD.

HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-601", error, "A signoff subcommand got an unknown option, an option without its value, the wrong number of arguments, a -marker that is not a marker of the item, or waive without -reason.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-602", error, "The signoff command got more than 64 words, or a word longer than 4 096 bytes or holding a NUL byte (Q-TAPEOUT-63).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-603", error, "No sign-off run: latest.json names none, the run id has no results.json, or the run folder has no profile.json.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-604", error, "A sign-off run folder cannot be deleted.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-605", warning, "A sign-off run's profile.json, or its reports rewritten after a waiver change, could not be written; the results files may be stale.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-606", error, "signoff panel: the host has no Sign-off panel (hefesto-cli, scripts run headless); the desktop opens the panel (Q-TAPEOUT-324).")
