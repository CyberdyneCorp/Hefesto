// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes of the manifest reader (group MAN), included by
// src/core/src/plugin/codes.cpp. Documented in docs/diagnostics/codes/plugin.md
// (section MAN).
// Owner: MANIFEST (m13-plugins design D3).

HEFESTO_PLUGIN_CODE("PLUGIN-MAN-001", error, "The plugin manifest's schema is newer than this Hefesto supports.")
HEFESTO_PLUGIN_CODE("PLUGIN-MAN-002", error, "The plugin manifest is invalid: a missing key, a wrong type, a broken rule or an input cap; the text names the key.")
HEFESTO_PLUGIN_CODE("PLUGIN-MAN-003", warning, "The plugin manifest has a top-level key this Hefesto does not know; it is ignored.")
