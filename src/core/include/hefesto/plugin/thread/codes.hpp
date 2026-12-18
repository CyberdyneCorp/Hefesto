// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The PLUGIN-THR-* and PLUGIN-PERF-* codes (declared in
// plugin/thread/codes.inc, documented in docs/diagnostics/codes/plugin.md
// sections THR and PERF). Owner: THREAD (openspec/changes/m13-plugins
// design D3, D9).

#pragma once

#include <string_view>

namespace hefesto::plugin::thread::codes {

/// A posted command did not run, or failed, on the command thread.
inline constexpr std::string_view kPostedFailed = "PLUGIN-THR-001";
/// 10 000 posted commands of the plugin are already waiting.
inline constexpr std::string_view kPostQueueFull = "PLUGIN-THR-002";
/// 64 tasks of the plugin are already queued or running.
inline constexpr std::string_view kTooManyTasks = "PLUGIN-THR-003";
/// Posted commands dropped (plugin disabled, session ended).
inline constexpr std::string_view kDropped = "PLUGIN-THR-004";
/// A task handle that is not running for the plugin, or a bad fraction.
inline constexpr std::string_view kBadTask = "PLUGIN-THR-005";
/// A task returned an error status other than HF_E_CANCELLED.
inline constexpr std::string_view kTaskFailed = "PLUGIN-THR-006";
/// A command-thread or UI-thread callback ran longer than 2 s.
inline constexpr std::string_view kLongCallback = "PLUGIN-PERF-001";

}  // namespace hefesto::plugin::thread::codes
