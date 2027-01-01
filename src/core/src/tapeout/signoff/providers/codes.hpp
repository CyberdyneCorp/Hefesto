// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Private constants of the PROVIDERS codes (providers/codes.inc, TAPEOUT-SIGNOFF-400..449).
//
// Owner: PROVIDERS.

#pragma once

#include <string_view>

namespace hefesto::tapeout::signoff::provider_codes {
inline constexpr std::string_view kNotAvailable = "TAPEOUT-SIGNOFF-401";
inline constexpr std::string_view kNoNetlist = "TAPEOUT-SIGNOFF-402";
inline constexpr std::string_view kLvsTooLarge = "TAPEOUT-SIGNOFF-403";
inline constexpr std::string_view kLvsMalformed = "TAPEOUT-SIGNOFF-404";
inline constexpr std::string_view kLvsPair = "TAPEOUT-SIGNOFF-405";
inline constexpr std::string_view kNoJson = "TAPEOUT-SIGNOFF-406";
inline constexpr std::string_view kFillStale = "TAPEOUT-SIGNOFF-407";
/// STRUCT's note that no provider knows the fill's freshness (141).
inline constexpr std::string_view kFillFreshnessUnknown = "TAPEOUT-SIGNOFF-141";
/// Round 3 reuses existing codes (no new rows in the tapeout table): a ring the
/// seal ring query found is the "seal ring found" note of STRUCT (143).
inline constexpr std::string_view kSealRingFound = "TAPEOUT-SIGNOFF-143";
}  // namespace hefesto::tapeout::signoff::provider_codes
