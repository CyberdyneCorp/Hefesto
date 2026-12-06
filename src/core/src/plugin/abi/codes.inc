// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// PLUGIN-* codes of plugin/abi (code groups LOAD 001-003, REG, DEPR; openspec/changes/
// m13-plugins design D3), included by plugin/codes.cpp. Owner: ABI.
// A line reads HEFESTO_PLUGIN_CODE("PLUGIN-GROUP-NNN", severity, "Summary.").
// Never renumber or reuse a released code. After a change regenerate
// docs/diagnostics/codes/plugin.md with `hefesto-cli --diagnostic-codes=plugin`.

// Loading: API negotiation (Requirements "API versioning", "Provisional API
// before Desktop 1.0", "Stable C ABI").
HEFESTO_PLUGIN_CODE("PLUGIN-LOAD-001", error, "The plugin's API version is not supported by this Hefesto, or it was built from another provisional header (the text names both versions or build ids); the plugin is not loaded.")
HEFESTO_PLUGIN_CODE("PLUGIN-LOAD-002", error, "hf_plugin_entry returned an error status; the plugin is not loaded.")
HEFESTO_PLUGIN_CODE("PLUGIN-LOAD-003", error, "hf_plugin_entry returned an hf_plugin_api smaller than the API 1.0 size; the plugin is not loaded.")
// Registration (Requirements "Extension points", "Plugin input limits").
HEFESTO_PLUGIN_CODE("PLUGIN-REG-001", error, "A registration of an extension kind the manifest does not declare (HF_E_UNDECLARED).")
HEFESTO_PLUGIN_CODE("PLUGIN-REG-002", error, "A command name or prefix that breaks the naming rules.")
HEFESTO_PLUGIN_CODE("PLUGIN-REG-003", error, "A registration outside init (HF_E_STATE).")
HEFESTO_PLUGIN_CODE("PLUGIN-REG-004", error, "A registration past a cap: registrations per kind, schema arguments, enum values, descriptor strings (HF_E_LIMIT).")
HEFESTO_PLUGIN_CODE("PLUGIN-REG-005", error, "A malformed descriptor or string from a plugin: struct_size too small, invalid UTF-8, an embedded NUL, a null pointer with a length (HF_E_INVALID_ARG).")
// Deprecation (Requirement "Deprecation policy").
HEFESTO_PLUGIN_CODE("PLUGIN-DEPR-001", info, "The plugin called a deprecated function (reported once per plugin, function and session, with the replacement).")
