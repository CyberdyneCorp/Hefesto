// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// PLUGIN-* codes of plugin/fault (code group FAULT; openspec/changes/
// m13-plugins design D3, D15), included by plugin/codes.cpp. Owner: FAULT.
// Documented in docs/diagnostics/codes/plugin.md (section FAULT).
// Never renumber or reuse a released code.

// Requirements "Fault handling", "Fault counter and breadcrumbs" (Q-PLUGIN-20, -21).
HEFESTO_PLUGIN_CODE("PLUGIN-FAULT-001", warning, "A plugin returned HF_E_INTERNAL, or a status outside the documented set, from 5 consecutive callbacks; it is disabled for this session (not stored; `plugin enable` enables it again).")
HEFESTO_PLUGIN_CODE("PLUGIN-FAULT-002", warning, "The previous session ended during a call into a plugin (an open breadcrumb); the text names the plugin, its version and the callback.")
HEFESTO_PLUGIN_CODE("PLUGIN-FAULT-003", warning, "The breadcrumb file could not be mapped; this session keeps its breadcrumbs in memory only.")
