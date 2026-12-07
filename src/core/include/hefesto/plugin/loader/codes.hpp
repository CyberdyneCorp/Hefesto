// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes of native loading (group LOAD 100-199, and LOAD-006 of
// Q-PLUGIN-10; declared in src/core/src/plugin/loader/codes.inc, documented
// in docs/diagnostics/codes/plugin.md section LOAD).
// Owner: LOADER (m13-plugins design D3).

#pragma once

#include <string_view>

namespace hefesto::plugin::loader::codes {

/// A dependency outside the plugin's bin/<platform>/ and the system allow
/// list, a run path other than $ORIGIN / @loader_path, or @executable_path.
inline constexpr std::string_view kLoadDependencyRefused = "PLUGIN-LOAD-006";
inline constexpr std::string_view kLoadMalformed = "PLUGIN-LOAD-101";
inline constexpr std::string_view kLoadMapFailed = "PLUGIN-LOAD-102";
inline constexpr std::string_view kLoadNoEntry = "PLUGIN-LOAD-103";
inline constexpr std::string_view kLoadNoLoader = "PLUGIN-LOAD-104";
inline constexpr std::string_view kLoadReaderCap = "PLUGIN-LOAD-105";
inline constexpr std::string_view kLoadBuiltinTable = "PLUGIN-LOAD-106";

}  // namespace hefesto::plugin::loader::codes
