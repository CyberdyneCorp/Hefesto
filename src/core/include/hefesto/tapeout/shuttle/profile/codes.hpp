// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The TAPEOUT-SHUTTLE-1NN codes of the profile reader, validator, sources
// and registry (src/core/src/tapeout/shuttle/profile/codes.inc) as constants,
// so callers and tests name a code once.
//
// Owner: PROFILE (openspec/changes/m13-tapeout-shuttle/design.md D3).

#pragma once

#include <string_view>

namespace hefesto::tapeout::shuttle::profile_codes {

inline constexpr std::string_view kSizeLimit = "TAPEOUT-SHUTTLE-101";
inline constexpr std::string_view kDepthLimit = "TAPEOUT-SHUTTLE-102";
inline constexpr std::string_view kArrayLimit = "TAPEOUT-SHUTTLE-103";
inline constexpr std::string_view kStringLimit = "TAPEOUT-SHUTTLE-104";
inline constexpr std::string_view kSyntax = "TAPEOUT-SHUTTLE-105";
inline constexpr std::string_view kSchema = "TAPEOUT-SHUTTLE-106";
inline constexpr std::string_view kPdk = "TAPEOUT-SHUTTLE-107";
inline constexpr std::string_view kPackagePath = "TAPEOUT-SHUTTLE-108";
inline constexpr std::string_view kPackageEntries = "TAPEOUT-SHUTTLE-109";
inline constexpr std::string_view kDuplicate = "TAPEOUT-SHUTTLE-110";
inline constexpr std::string_view kTopRule = "TAPEOUT-SHUTTLE-111";
inline constexpr std::string_view kProjectFileLimit = "TAPEOUT-SHUTTLE-112";
inline constexpr std::string_view kNotFound = "TAPEOUT-SHUTTLE-113";
inline constexpr std::string_view kProjectRead = "TAPEOUT-SHUTTLE-114";
inline constexpr std::string_view kTtTemplate = "TAPEOUT-SHUTTLE-115";
inline constexpr std::string_view kAliasIgnored = "TAPEOUT-SHUTTLE-116";
inline constexpr std::string_view kShadowed = "TAPEOUT-SHUTTLE-117";

}  // namespace hefesto::tapeout::shuttle::profile_codes
