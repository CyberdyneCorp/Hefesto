// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// OPS-TEMPLATE codes (src/core/src/ops/templates/codes.inc,
// docs/diagnostics/codes/ops.md section TEMPLATE; Q-TAPEOUT-148, -153).
//
// Owner: PROJECT.

#pragma once

#include <string_view>

namespace hefesto::ops::templates::codes {

inline constexpr std::string_view kManifestSize = "OPS-TEMPLATE-001";   // template.json over 64 KiB
inline constexpr std::string_view kDepth = "OPS-TEMPLATE-002";          // nesting deeper than 16
inline constexpr std::string_view kMalformed = "OPS-TEMPLATE-003";      // syntax, member, format, kind, id
inline constexpr std::string_view kFileCount = "OPS-TEMPLATE-004";      // more than 256 files
inline constexpr std::string_view kPath = "OPS-TEMPLATE-005";           // a path rule
inline constexpr std::string_view kSymlink = "OPS-TEMPLATE-006";        // a symbolic link on a path
inline constexpr std::string_view kTotalSize = "OPS-TEMPLATE-007";      // more than 16 MiB in all
inline constexpr std::string_view kDestination = "OPS-TEMPLATE-008";    // duplicate or reserved destination
inline constexpr std::string_view kMissingFile = "OPS-TEMPLATE-009";    // listed file missing or not a file
inline constexpr std::string_view kRefused = "OPS-TEMPLATE-010";        // warning: a user template not offered
inline constexpr std::string_view kDuplicateId = "OPS-TEMPLATE-011";    // id already used for that PDK

}  // namespace hefesto::ops::templates::codes
