// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Constants of the OPS-CONSENT codes (src/core/src/ops/consent/codes.inc,
// docs/diagnostics/codes/ops.md section CONSENT).
//
// Owner: CONSENT.

#pragma once

#include <string_view>

namespace hefesto::ops::consent::codes {

inline constexpr std::string_view kIgnoredLayer = "OPS-CONSENT-001";
inline constexpr std::string_view kInvalidValue = "OPS-CONSENT-002";
inline constexpr std::string_view kFirstLaunchMalformed = "OPS-CONSENT-003";
inline constexpr std::string_view kSiteMalformed = "OPS-CONSENT-004";
inline constexpr std::string_view kUsage = "OPS-CONSENT-005";
inline constexpr std::string_view kNotUserOrigin = "OPS-CONSENT-006";

}  // namespace hefesto::ops::consent::codes
