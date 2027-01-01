// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// TAPEOUT-SHUTTLE-300..399: package paths, target folder, writer, assembly,
// companion views, manifest, .zip and package validation
// (openspec/changes/m13-tapeout-shuttle/design.md D7-D9, D12). Included by
// tapeout/shuttle/codes.inc. Constants: package/codes.hpp. Owner: PACKAGE.

HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-300", error, "An expanded package path breaks a path rule of Q-TAPEOUT-24 (absolute, `..`, `.`, empty segment, NUL, backslash, colon or length); nothing is written.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-301", error, "A package path names a placeholder that is unknown or has no value for this export; nothing is written.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-302", error, "The target folder is refused: it is not empty, not a clone of the program template and not an earlier Hefesto export (Q-TAPEOUT-30); nothing is written.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-303", error, "The target folder, or a folder on the path to a package file, is a symbolic link; export does not write through one and nothing is written.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-304", error, "A package file could not be written (the operating system's reason is named); no manifest is written.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-305", warning, "A file listed by the earlier MANIFEST.sha256 is not part of this export; it is kept and reported (Q-TAPEOUT-30).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-306", error, "MANIFEST.sha256 is larger than 1 MiB, has more than 16 384 lines or a malformed line; the folder is not an earlier Hefesto export.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-307", error, "The `.zip` would hold more than 65 535 entries (Q-TAPEOUT-28); no archive is written.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-308", error, "The `.zip` would reach 4 GiB (Q-TAPEOUT-28); no archive is written.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-309", error, "The `.zip` could not be written (compression or file error); no archive is left.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-310", error, "The top cell of the export is not in the layout.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-311", error, "The top cell name breaks the profile's top rule (`literal`, `pattern` or `from_field`).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-312", error, "The slot or tiles name is not one of the profile's slots, or the profile needs one and none was given.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-313", error, "A program identification cell the profile requires (wafer.space Chip-on-Board) is missing or used more than once.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-314", warning, "Draft export: a required seal-ring or fill step could not run; the package is written and is never ready.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-315", error, "A layout view of the package (GDS, OASIS, LEF, DEF or .mag) could not be produced; the writer's own diagnostic follows.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-316", warning, "A port has no `class`; it is written `inout` in the black-box Verilog (Q-TAPEOUT-29).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-317", error, "A bus of the black-box Verilog has missing bits (Q-TAPEOUT-29); the text names them.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-318", error, "The gate-level netlist's top module lacks power pins the profile requires; the text names them.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-319", error, "The gate-level netlist cannot be read, or has no module named after the top.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-320", error, "A required package file is missing from the package folder.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-321", error, "The layout file's top structure or file stem does not equal the package top name.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-322", error, "The written GDS holds a layer/datatype the profile forbids.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-323", error, "The written GDS database unit is not 0.001 um, which the profile requires.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-324", error, "The package layout file cannot be read back (malformed GDS, bad gzip or over the size limit).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-325", error, "The source of a required copied package file was not found in the project or the target folder; nothing is written.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-326", info, "An optional package file was skipped because its source was not found.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-327", error, "The export was cancelled; no MANIFEST.sha256 and no temporary file are left.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-328", error, "A port must add geometry but the user's top cell already has the package top name (Q-TAPEOUT-157); rename the design cell or name another top.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-329", error, "The layout format option names a format other than gds, gds.gz or oas, or the profile has no layout entry it can apply to.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-330", warning, "A forbidden layer of the profile has no GDS layer number, so the written GDS cannot be checked for it (Q-TAPEOUT-245).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-331", error, "The package GDS is over a scan limit: a plain file over 4 GiB, a gzip file over 1 GiB, or a structure table over 256 MiB (Q-TAPEOUT-246).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-332", error, "The design's own fill cell is stale (the layout changed after its fill was made, or the fill was not made by `fillgen`) while the fill generator is available; run `fillgen run` and export again. Nothing is written (Q-TAPEOUT-343).")
