// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes of the plugin set (groups LOAD 004-099 and DEP; declared
// in src/core/src/plugin/registry/codes.inc, documented in
// docs/diagnostics/codes/plugin.md sections LOAD and DEP).
// Owner: LOADER (m13-plugins design D3).

#pragma once

#include <string_view>

namespace hefesto::plugin::registry::codes {

inline constexpr std::string_view kDepConflict = "PLUGIN-DEP-001";
inline constexpr std::string_view kDepHostVersion = "PLUGIN-DEP-002";
inline constexpr std::string_view kDepCycle = "PLUGIN-DEP-003";
inline constexpr std::string_view kDepSearchCap = "PLUGIN-DEP-004";

inline constexpr std::string_view kLoadDependentSkipped = "PLUGIN-LOAD-004";
inline constexpr std::string_view kLoadInitFailed = "PLUGIN-LOAD-005";
inline constexpr std::string_view kLoadUnsigned = "PLUGIN-LOAD-007";
inline constexpr std::string_view kLoadSafeMode = "PLUGIN-LOAD-008";
inline constexpr std::string_view kLoadUnknownPlugin = "PLUGIN-LOAD-009";
inline constexpr std::string_view kLoadPlatform = "PLUGIN-LOAD-010";
inline constexpr std::string_view kLoadDirectory = "PLUGIN-LOAD-011";
inline constexpr std::string_view kLoadPrefixTaken = "PLUGIN-LOAD-012";
inline constexpr std::string_view kLoadState = "PLUGIN-LOAD-014";
inline constexpr std::string_view kLoadDependentDisabled = "PLUGIN-LOAD-016";
inline constexpr std::string_view kLoadDeveloperGrant = "PLUGIN-LOAD-017";
/// A script plugin on a host without a script-plugin factory (round 2).
inline constexpr std::string_view kLoadNoScripts = "PLUGIN-LOAD-018";

}  // namespace hefesto::plugin::registry::codes
