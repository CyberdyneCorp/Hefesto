// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// TAPEOUT-SHUTTLE-100..199: the program profile reader, validator, sources
// and registry (capability tapeout-shuttle-packages "Program profile format",
// "Built-in program profiles", "Tiny Tapeout pin template selection",
// "Program sources and verification", "Package input limits"), included by
// tapeout/shuttle/codes.inc. One line per code:
//   HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-1NN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released. Describe each code in the
// "Profiles" subsection of docs/diagnostics/codes/tapeout.md.
//
// Owner: PROFILE (openspec/changes/m13-tapeout-shuttle/design.md D3, tasks.md section 3).

HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-101", error, "A program profile is larger than the profile size limit (1 MiB); it is refused before it is parsed.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-102", error, "A program profile nests deeper than the profile depth limit (32); it is refused while it is parsed.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-103", error, "An array of a program profile has more than the profile array limit (4096 items); the profile is refused while it is parsed.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-104", error, "A string or key of a program profile is longer than the profile string limit (4096 bytes); the profile is refused while it is parsed.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-105", error, "A program profile is not valid JSON.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-106", error, "A program profile does not follow the profile schema: a member is missing, has the wrong type or an unknown value.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-107", error, "A program profile names a PDK family or variant that the PDK catalog does not list as manufacturable.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-108", error, "A package path of a program profile breaks the package path rules (relative, no '..', '.' or empty segment, no NUL, backslash or colon, 255 bytes per segment, 1024 in all).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-109", error, "A program profile lists more than the package entry limit (256 entries).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-110", error, "A program profile repeats a key in one JSON object, an id, alias, slot name, check id or package path.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-111", error, "The top rule of a program profile has none or more than one of the forms literal, pattern and from_field, or an empty name.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-112", warning, "The project profile folder holds more than the project profile limit (64 files); the files after the first 64 are ignored.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-113", error, "No available program profile has this id or alias.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-114", error, "A project profile file cannot be read; it is skipped.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-115", error, "The profile has no Tiny Tapeout pin template for the project's PDK and tiles.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-116", warning, "An alias of a program profile names another profile's id or an alias already taken; the alias is ignored.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-117", warning, "Two profiles of one source have the same id; the higher version is used (on equal versions the file read first) and the other is ignored.")
