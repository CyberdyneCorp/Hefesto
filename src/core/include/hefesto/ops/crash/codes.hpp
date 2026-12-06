// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Constants of the OPS-CRASH codes (src/core/src/ops/crash/codes.inc,
// docs/diagnostics/codes/ops.md section CRASH).
//
// Owner: CRASH.

#pragma once

#include <string_view>

namespace hefesto::ops::crash::codes {

inline constexpr std::string_view kRawSize = "OPS-CRASH-001";
inline constexpr std::string_view kRawMagic = "OPS-CRASH-002";
inline constexpr std::string_view kRawVersion = "OPS-CRASH-003";
inline constexpr std::string_view kReportTooLarge = "OPS-CRASH-004";
inline constexpr std::string_view kNoSuchReport = "OPS-CRASH-005";
inline constexpr std::string_view kPendingCapped = "OPS-CRASH-006";
inline constexpr std::string_view kSentLogTruncated = "OPS-CRASH-007";
inline constexpr std::string_view kStoreIo = "OPS-CRASH-008";
inline constexpr std::string_view kUsage = "OPS-CRASH-009";

}  // namespace hefesto::ops::crash::codes
