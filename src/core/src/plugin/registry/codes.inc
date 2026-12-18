// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes of the plugin set (groups DEP and LOAD 004-099), included
// by src/core/src/plugin/codes.cpp. Documented in
// docs/diagnostics/codes/plugin.md (sections DEP and LOAD).
// Owner: LOADER (m13-plugins design D3).

HEFESTO_PLUGIN_CODE("PLUGIN-DEP-001", error, "The plugin set does not resolve: no assignment satisfies every dependency range; the text names each conflicting requirement and nothing changes.")
HEFESTO_PLUGIN_CODE("PLUGIN-DEP-002", error, "A plugin's `hefesto` range does not contain this Hefesto's version; the plugin is not loaded.")
HEFESTO_PLUGIN_CODE("PLUGIN-DEP-003", error, "The chosen plugins form a dependency cycle, listed from its smallest id; nothing changes.")
HEFESTO_PLUGIN_CODE("PLUGIN-DEP-004", error, "Dependency resolution stopped after 10 000 steps; nothing changes.")
HEFESTO_PLUGIN_CODE("PLUGIN-LOAD-004", error, "A plugin was skipped because a plugin it depends on is not active (it failed or was not loaded).")
HEFESTO_PLUGIN_CODE("PLUGIN-LOAD-005", error, "A plugin's init failed; the plugin is `failed` and its registrations are removed.")
HEFESTO_PLUGIN_CODE("PLUGIN-LOAD-007", warning, "An unsigned plugin (user, system or extra root) was not loaded because developer mode is off.")
HEFESTO_PLUGIN_CODE("PLUGIN-LOAD-008", info, "Safe mode: no third-party plugin is loaded.")
HEFESTO_PLUGIN_CODE("PLUGIN-LOAD-009", error, "No plugin with this id is installed.")
HEFESTO_PLUGIN_CODE("PLUGIN-LOAD-010", error, "A native plugin has no library for this platform.")
HEFESTO_PLUGIN_CODE("PLUGIN-LOAD-011", warning, "A manifest's id or version does not match its <id>/<version> directory; it is not loaded.")
HEFESTO_PLUGIN_CODE("PLUGIN-LOAD-012", error, "A plugin's prefix is already used by another active plugin; it is not loaded.")
HEFESTO_PLUGIN_CODE("PLUGIN-LOAD-014", error, "The plugin set cannot do this in the current state (no plugin runtime, or no state store).")
HEFESTO_PLUGIN_CODE("PLUGIN-LOAD-016", warning, "A plugin was disabled because a plugin it depends on was disabled.")
HEFESTO_PLUGIN_CODE("PLUGIN-LOAD-017", warning, "A development-root plugin was granted its declared permissions without a consent sheet (desktop developer mode, until the consent sheet lands).")
HEFESTO_PLUGIN_CODE("PLUGIN-LOAD-018", error, "A script plugin cannot load: this host has no script-plugin support (no script factory); the plugin is `failed`.")
