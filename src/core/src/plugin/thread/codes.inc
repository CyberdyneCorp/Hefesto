// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// PLUGIN-* codes of plugin/thread (code groups THR and PERF; openspec/changes/
// m13-plugins design D3, D9), included by plugin/codes.cpp. Owner: THREAD.
// Documented in docs/diagnostics/codes/plugin.md (sections THR and PERF).
// Never renumber or reuse a released code.

// Requirement "Threading rules": post_command and submit_task (Q-PLUGIN-50, -52).
HEFESTO_PLUGIN_CODE("PLUGIN-THR-001", error, "A command a plugin posted with post_command did not run, or failed, when the command thread reached it; the text names the command and the reason.")
HEFESTO_PLUGIN_CODE("PLUGIN-THR-002", error, "post_command refused: 10 000 posted commands of this plugin are already waiting (HF_E_LIMIT).")
HEFESTO_PLUGIN_CODE("PLUGIN-THR-003", error, "submit_task refused: 64 tasks of this plugin are already queued or running (HF_E_LIMIT).")
HEFESTO_PLUGIN_CODE("PLUGIN-THR-004", info, "Posted commands of a plugin that was disabled, or of a session that ended, were dropped; the text gives the count.")
HEFESTO_PLUGIN_CODE("PLUGIN-THR-005", error, "task_progress or task_cancelled was given a task that is not running for this plugin, or a progress fraction outside 0 to 1 (HF_E_INVALID_ARG).")
HEFESTO_PLUGIN_CODE("PLUGIN-THR-006", error, "A plugin task returned an error status other than HF_E_CANCELLED.")
// Long callbacks (design D9).
HEFESTO_PLUGIN_CODE("PLUGIN-PERF-001", warning, "A plugin callback ran longer than 2 s on the command thread or the UI thread; the text names the plugin, the callback and the time (move long work to a task).")
