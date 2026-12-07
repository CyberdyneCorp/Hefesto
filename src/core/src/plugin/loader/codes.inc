// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes of native loading (LOAD-006 of Q-PLUGIN-10 and group LOAD
// 100-199), included by src/core/src/plugin/codes.cpp. Documented in
// docs/diagnostics/codes/plugin.md (section LOAD).
// Owner: LOADER (m13-plugins design D3).

HEFESTO_PLUGIN_CODE("PLUGIN-LOAD-006", error, "A native plugin's dependency or run path is refused: not in its bin/<platform>/, not a system library, a run path other than its own directory, or @executable_path.")
HEFESTO_PLUGIN_CODE("PLUGIN-LOAD-101", error, "A native plugin library is malformed, truncated or not a supported ELF or Mach-O library.")
HEFESTO_PLUGIN_CODE("PLUGIN-LOAD-102", error, "A native plugin library could not be mapped; the text gives the system's reason.")
HEFESTO_PLUGIN_CODE("PLUGIN-LOAD-103", error, "A native plugin library exports no hf_plugin_entry.")
HEFESTO_PLUGIN_CODE("PLUGIN-LOAD-104", error, "This host loads no native code (no native loader service).")
HEFESTO_PLUGIN_CODE("PLUGIN-LOAD-105", error, "The dependency reader reached a cap: 64 MiB of headers, 256 dependencies, 64 run paths or 256 libraries.")
HEFESTO_PLUGIN_CODE("PLUGIN-LOAD-106", error, "The built-in plugin table has an invalid row (no entry function or a duplicate prefix).")
