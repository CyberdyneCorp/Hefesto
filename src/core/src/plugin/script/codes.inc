// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// PLUGIN-* codes of plugin/script (code group SCR; openspec/changes/
// m13-plugins design D3, D19), included by plugin/codes.cpp. Owner: SCRIPT.
// A line reads HEFESTO_PLUGIN_CODE("PLUGIN-GROUP-NNN", severity, "Summary.").
// Never renumber or reuse a released code. After a change regenerate
// docs/diagnostics/codes/plugin.md with `hefesto-cli --diagnostic-codes=plugin`.

HEFESTO_PLUGIN_CODE("PLUGIN-SCR-001", error, "A script plugin callback (init, a command, an importer, an exporter or shutdown) raised a Tcl error; the text names the callback, the entry script and the line.")
HEFESTO_PLUGIN_CODE("PLUGIN-SCR-002", error, "A script plugin callback ran longer than its time limit (10 s by default) and was interrupted: plugin time limit exceeded.")
HEFESTO_PLUGIN_CODE("PLUGIN-SCR-003", error, "A script plugin held more than its memory limit through Tcl's allocator: plugin memory limit exceeded; the interpreter is recreated and init runs again.")
HEFESTO_PLUGIN_CODE("PLUGIN-SCR-004", warning, "A plugins.script.timeLimitSeconds.<id> or plugins.script.memoryLimitMiB.<id> value outside its range was clamped, or one that is not a whole number was ignored.")
HEFESTO_PLUGIN_CODE("PLUGIN-SCR-005", error, "A hefesto::plugin call with malformed words: a wrong word count, an unknown option, handle or severity, a bad number, or a result past its cap.")
HEFESTO_PLUGIN_CODE("PLUGIN-SCR-006", error, "A script plugin cannot be loaded: it is not a script plugin, it names no entry script, or no session is attached to run it in.")
HEFESTO_PLUGIN_CODE("PLUGIN-SCR-007", error, "A developer-mode reload of a script plugin was asked outside developer mode.")
HEFESTO_PLUGIN_CODE("PLUGIN-SCR-008", error, "A script plugin's init failed again after a memory reset; it answers no call until it is reloaded or re-enabled.")
