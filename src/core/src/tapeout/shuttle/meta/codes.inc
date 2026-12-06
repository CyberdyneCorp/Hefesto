// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes TAPEOUT-SHUTTLE-200..299 of META (the info.yaml YAML
// subset, Tiny Tapeout and, from round 2, IHP metadata), included by
// src/core/src/tapeout/shuttle/codes.inc when present. One line per code:
//   HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; describe the codes in the
// "Metadata" subsection of SHUTTLE in docs/diagnostics/codes/tapeout.md.
//
// Owner: META (openspec/changes/m13-tapeout-shuttle/design.md D3, D6, D12).
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-201", error, "info.yaml is larger than the size limit (256 KiB, Q-TAPEOUT-24); the read is refused.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-202", error, "info.yaml has more lines than the line limit (4 096, Q-TAPEOUT-24); the read is refused.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-203", error, "An info.yaml line is longer than the line-length limit (4 096 bytes, Q-TAPEOUT-24); the read is refused.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-204", error, "info.yaml collections are nested deeper than the depth limit (16, Q-TAPEOUT-24); the read is refused.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-205", error, "info.yaml uses an anchor (`&`), which the YAML subset refuses (Q-TAPEOUT-23).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-206", error, "info.yaml uses an alias (`*`), which the YAML subset refuses (Q-TAPEOUT-23).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-207", error, "info.yaml uses a tag (`!`), which the YAML subset refuses (Q-TAPEOUT-23).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-208", error, "info.yaml holds a second document (`---`), which the YAML subset refuses (Q-TAPEOUT-23).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-209", error, "info.yaml uses a flow collection other than `[]` or `{}`, which the YAML subset refuses (Q-TAPEOUT-23).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-210", error, "info.yaml is not valid YAML at the named line (indentation, tab, control character, stray indicator, bad escape or trailing text).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-211", error, "info.yaml uses valid YAML outside the subset (block or multi-line scalar, complex key, directive, nested collection on an item's line, content on a marker line).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-212", error, "info.yaml repeats a key in one mapping.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-220", error, "An info.yaml edit names a path whose parent is not a block mapping, or replaces a collection.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-230", error, "A Tiny Tapeout `project` key is missing, empty or invalid (tt-support-tools' message).")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-231", error, "The Tiny Tapeout `top_module` is missing or does not start with `tt_um_`.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-232", error, "Projects with VAPWR power need at least one analog pin.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-233", error, "The Tiny Tapeout `pinout` section is missing, lacks a pin key or has keys that are not pins.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-234", error, "The Tiny Tapeout `yaml_version` is missing or is not 6.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-235", error, "The GDS file stem does not equal the Tiny Tapeout `top_module`.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-236", error, "The Tiny Tapeout `tiles` value is missing or not one of the profile's tile names.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-240", error, "doc/info.json is larger than 256 KiB or nested deeper than 32 levels (Q-TAPEOUT-24); the read is refused.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-241", error, "doc/info.json is not a JSON object.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-242", error, "The IHP repository name is not IHP__<abbrev><NNNN> with an abbreviation of the profile's category table.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-243", error, "doc/info.json `top_cell_name` differs from the layout's top cell; the text names both.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-244", error, "A doc/info.json `release` path does not name the folder the export writes.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-245", error, "doc/info.json `design_type` has no TRL template in the profile.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-246", error, "doc/info.json lacks a key the requirement names.")
