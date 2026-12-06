// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// OPS-TEMPLATE-* codes (capability hefesto-onboarding-and-help, "Template
// format and limits"; Q-TAPEOUT-148, -153), included by ops/codes.cpp.
// Constants: hefesto/ops/templates/codes.hpp. Document every code in
// docs/diagnostics/codes/ops.md (section TEMPLATE).
//
// Owner: PROJECT.

HEFESTO_OPS_CODE("OPS-TEMPLATE-001", error, "A template's `template.json` is larger than 64 KiB; the template is refused.")
HEFESTO_OPS_CODE("OPS-TEMPLATE-002", error, "A template's `template.json` nests arrays or objects deeper than 16; the template is refused.")
HEFESTO_OPS_CODE("OPS-TEMPLATE-003", error, "A template's `template.json` is not valid `hefesto-template/1`: a syntax error, a missing or mistyped member, an unknown format or kind, or an invalid id.")
HEFESTO_OPS_CODE("OPS-TEMPLATE-004", error, "A template lists more than 256 files; the template is refused.")
HEFESTO_OPS_CODE("OPS-TEMPLATE-005", error, "A template path breaks a path rule (absolute, `..`, `.` or empty segment, backslash, a segment over 255 bytes or a path over 1 024 bytes), before or after placeholder substitution.")
HEFESTO_OPS_CODE("OPS-TEMPLATE-006", error, "A template file or a project target path passes through a symbolic link; nothing is read or written through it.")
HEFESTO_OPS_CODE("OPS-TEMPLATE-007", error, "The files a template lists exceed 16 MiB in all; the template is refused.")
HEFESTO_OPS_CODE("OPS-TEMPLATE-008", error, "Two template files have the same destination, or a destination is `hefesto.project`, which the project writer owns.")
HEFESTO_OPS_CODE("OPS-TEMPLATE-009", error, "A file a template lists is missing or is not a regular file.")
HEFESTO_OPS_CODE("OPS-TEMPLATE-010", warning, "A user template was refused and is not offered; the message names the reason and its code.")
HEFESTO_OPS_CODE("OPS-TEMPLATE-011", error, "A user template uses an id that another template already uses for one of its PDK variants; the template is refused.")
