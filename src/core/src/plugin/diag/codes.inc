// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// PLUGIN-* codes of plugin/diag (code groups DIAG; openspec/changes/
// m13-plugins design D3), included by plugin/codes.cpp. Owner: ABI.
// A line reads HEFESTO_PLUGIN_CODE("PLUGIN-GROUP-NNN", severity, "Summary.").
// Never renumber or reuse a released code. After a change regenerate
// docs/diagnostics/codes/plugin.md with `hefesto-cli --diagnostic-codes=plugin`.

// Requirements "Diagnostics from plugins", "Plugin input limits".
HEFESTO_PLUGIN_CODE("PLUGIN-DIAG-001", warning, "A plugin diagnostic whose code is not `<PREFIX>-<WORD>-<nnn>`; the plugin's severity is kept and its code is in the text.")
HEFESTO_PLUGIN_CODE("PLUGIN-DIAG-002", warning, "More than 10 000 diagnostics in one plugin callback; the rest were dropped (the text gives the count).")
