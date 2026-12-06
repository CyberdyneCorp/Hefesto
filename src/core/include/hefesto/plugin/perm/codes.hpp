// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The PLUGIN-SEC-* codes (owner PERM; openspec/changes/m13-plugins design
// D3). The table rows are in src/core/src/plugin/perm/codes.inc.
//
// Owner: PERM.

#pragma once

#include <string_view>

namespace hefesto::plugin::codes {

inline constexpr std::string_view kSecPermission = "PLUGIN-SEC-001";
inline constexpr std::string_view kSecStateFile = "PLUGIN-SEC-002";
inline constexpr std::string_view kSecOutsideProject = "PLUGIN-SEC-003";
inline constexpr std::string_view kSecYesPermissions = "PLUGIN-SEC-004";
inline constexpr std::string_view kSecMisclassified = "PLUGIN-SEC-005";
inline constexpr std::string_view kSecBadPermission = "PLUGIN-SEC-006";

}  // namespace hefesto::plugin::codes
