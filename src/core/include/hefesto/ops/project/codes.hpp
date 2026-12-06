// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// OPS-PROJECT codes (src/core/src/ops/project/codes.inc,
// docs/diagnostics/codes/ops.md section PROJECT; Q-TAPEOUT-147).
//
// Owner: PROJECT.

#pragma once

#include <string_view>

namespace hefesto::ops::project::codes {

inline constexpr std::string_view kName = "OPS-PROJECT-001";            // project name rule
inline constexpr std::string_view kFolderNotEmpty = "OPS-PROJECT-002";  // folder exists and is not an empty folder
inline constexpr std::string_view kParentMissing = "OPS-PROJECT-003";   // the parent folder does not exist
inline constexpr std::string_view kNoTemplate = "OPS-PROJECT-004";      // no such template for the PDK
inline constexpr std::string_view kPdkMissing = "OPS-PROJECT-005";      // PDK not installed (install command)
inline constexpr std::string_view kPdkVersion = "OPS-PROJECT-006";      // version not installed or ambiguous
inline constexpr std::string_view kSetting = "OPS-PROJECT-007";         // bad -units, -magic-compat or -agent value
inline constexpr std::string_view kWriteFailed = "OPS-PROJECT-008";     // creation failed; nothing left behind
inline constexpr std::string_view kCreated = "OPS-PROJECT-009";         // info: project created

}  // namespace hefesto::ops::project::codes
