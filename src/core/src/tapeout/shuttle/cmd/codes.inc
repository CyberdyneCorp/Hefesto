// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// TAPEOUT-SHUTTLE-400..499: the `shuttle` command and hefesto-cli --shuttle
// (openspec/changes/m13-tapeout-shuttle/design.md D10). Included by
// tapeout/shuttle/codes.inc. Owner: CMD.

HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-400", error, "Wrong arguments to `shuttle`; the text gives the usage of the subcommand.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-401", error, "Unknown `shuttle` subcommand; the subcommands are profiles, export, validate and metadata.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-402", error, "`shuttle metadata`: the profile has no metadata file, the package folder has none, or the key is not there.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-403", info, "One line of the shuttle readiness summary or of a validation report.")
