// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// PLUGIN-* codes of plugin/panel (code group PANEL; openspec/changes/
// m13-plugins design D3, D20), included by plugin/codes.cpp. Owner: PANEL.
// A line reads HEFESTO_PLUGIN_CODE("PLUGIN-GROUP-NNN", severity, "Summary.").
// Never renumber or reuse a released code. After a change regenerate
// docs/diagnostics/codes/plugin.md with `hefesto-cli --diagnostic-codes=plugin`.
// Panels (Requirement "Panels and views").
HEFESTO_PLUGIN_CODE("PLUGIN-PANEL-001", error, "A malformed plugin panel tree or panel update: unknown node or key, wrong value kind, missing key, duplicate id, undeclared or mistyped variable, unreadable image header (HF_E_INVALID_ARG).")
HEFESTO_PLUGIN_CODE("PLUGIN-PANEL-002", error, "A plugin panel past a cap: nodes, depth, table cells, image size, plot series or points, variables, strings (HF_E_LIMIT).")
HEFESTO_PLUGIN_CODE("PLUGIN-PANEL-003", error, "A panel update names a panel or variable the plugin has not registered (HF_E_NOT_FOUND).")
