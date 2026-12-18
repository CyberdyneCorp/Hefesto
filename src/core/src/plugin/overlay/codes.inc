// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// PLUGIN-* codes of plugin/overlay (code group OVL; openspec/changes/
// m13-plugins design D3, D20), included by plugin/codes.cpp. Owner: OVERLAY.
// A line reads HEFESTO_PLUGIN_CODE("PLUGIN-GROUP-NNN", severity, "Summary.").
// Never renumber or reuse a released code. After a change regenerate
// docs/diagnostics/codes/plugin.md with `hefesto-cli --diagnostic-codes=plugin`.
// Overlays (Requirement "Overlays").
HEFESTO_PLUGIN_CODE("PLUGIN-OVL-001", error, "A malformed plugin overlay dataset: unknown kind, key or colour map, wrong value kind, missing key, bad range, geometry or time axis (HF_E_INVALID_ARG).")
HEFESTO_PLUGIN_CODE("PLUGIN-OVL-002", error, "A plugin overlay dataset past a cap: items, polygon vertices, time steps, samples, strings (HF_E_LIMIT).")
HEFESTO_PLUGIN_CODE("PLUGIN-OVL-003", error, "overlay_clear names a dataset the plugin has not published (HF_E_NOT_FOUND).")
