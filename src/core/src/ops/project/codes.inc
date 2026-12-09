// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// OPS-PROJECT-* codes (capability hefesto-onboarding-and-help, "New-project
// command and atomic creation"; Q-TAPEOUT-147), included by ops/codes.cpp.
// Constants: hefesto/ops/project/codes.hpp. Document every code in
// docs/diagnostics/codes/ops.md (section PROJECT).
//
// Owner: PROJECT.

HEFESTO_OPS_CODE("OPS-PROJECT-001", error, "The project name (the folder's last component) does not match `[A-Za-z][A-Za-z0-9_]{0,63}`; nothing is written.")
HEFESTO_OPS_CODE("OPS-PROJECT-002", error, "The project folder exists and is not an empty folder (it holds files, is a file or is a symbolic link); nothing is written.")
HEFESTO_OPS_CODE("OPS-PROJECT-003", error, "The parent folder of the project folder does not exist; nothing is written.")
HEFESTO_OPS_CODE("OPS-PROJECT-004", error, "No template with that id is offered for the PDK; `project templates <pdk>` lists them.")
HEFESTO_OPS_CODE("OPS-PROJECT-005", error, "The PDK, or the PDK version, is not installed; the message gives the `pdk install` command.")
HEFESTO_OPS_CODE("OPS-PROJECT-006", error, "The PDK version is ambiguous: several versions are installed and none is enabled, or the version prefix matches several.")
HEFESTO_OPS_CODE("OPS-PROJECT-007", error, "A project setting has a bad value (`-units`, `-magic-compat`, `-agent`, or a template's setting default).")
HEFESTO_OPS_CODE("OPS-PROJECT-008", error, "Writing the project failed; the temporary folder was removed and nothing was left behind.")
HEFESTO_OPS_CODE("OPS-PROJECT-009", info, "A project was created: the folder, the template and the PDK version.")
