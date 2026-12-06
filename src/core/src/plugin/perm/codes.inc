// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// PLUGIN-* codes of plugin/perm (code groups SEC; openspec/changes/
// m13-plugins design D3), included by plugin/codes.cpp. Owner: PERM.
// A line reads HEFESTO_PLUGIN_CODE("PLUGIN-GROUP-NNN", severity, "Summary.").
// Never renumber or reuse a released code. After a change regenerate
// docs/diagnostics/codes/plugin.md with `hefesto-cli --diagnostic-codes=plugin`.

// Requirements "Permissions", "Built-in command classes for plugins", "Grant
// and state store".
HEFESTO_PLUGIN_CODE("PLUGIN-SEC-001", error, "A host call or command needs a permission the plugin was not granted, or is denied to plugins (HF_E_PERMISSION; the text names plugin, function and permission).")
HEFESTO_PLUGIN_CODE("PLUGIN-SEC-002", error, "The plugin state file state.json cannot be read or written: too large, malformed or of an unknown schema.")
HEFESTO_PLUGIN_CODE("PLUGIN-SEC-003", error, "A file-writing command run by a plugin targets a path outside the project folder, or its output path cannot be determined (HF_E_PERMISSION).")
HEFESTO_PLUGIN_CODE("PLUGIN-SEC-004", error, "A plugin from a development root declares a permission that --yes-permissions does not list; the plugin is not loaded.")
HEFESTO_PLUGIN_CODE("PLUGIN-SEC-005", error, "Internal error: a command classified read changed the design when a plugin ran it; it was rolled back (the command is misclassified).")
HEFESTO_PLUGIN_CODE("PLUGIN-SEC-006", error, "A permission string that is not in the permission table, or a malformed network host.")
