// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The PLUGIN-* codes owned by ABI (groups LOAD 001-003, REG, DEPR, DIAG;
// openspec/changes/m13-plugins design D3). The table rows are in
// src/core/src/plugin/abi/codes.inc and diag/codes.inc.
//
// Owner: ABI.

#pragma once

#include <string_view>

namespace hefesto::plugin::codes {

inline constexpr std::string_view kLoadApiVersion = "PLUGIN-LOAD-001";
inline constexpr std::string_view kLoadEntryFailed = "PLUGIN-LOAD-002";
inline constexpr std::string_view kLoadShortPluginApi = "PLUGIN-LOAD-003";

inline constexpr std::string_view kRegUndeclared = "PLUGIN-REG-001";
inline constexpr std::string_view kRegBadName = "PLUGIN-REG-002";
inline constexpr std::string_view kRegOutsideInit = "PLUGIN-REG-003";
inline constexpr std::string_view kRegLimit = "PLUGIN-REG-004";
inline constexpr std::string_view kRegMalformed = "PLUGIN-REG-005";

inline constexpr std::string_view kDeprecated = "PLUGIN-DEPR-001";

inline constexpr std::string_view kDiagRewritten = "PLUGIN-DIAG-001";
inline constexpr std::string_view kDiagDropped = "PLUGIN-DIAG-002";

}  // namespace hefesto::plugin::codes
