// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Private constants of the WAIVE codes (waivers/codes.inc, TAPEOUT-SIGNOFF-500..549).
//
// Owner: WAIVE.

#pragma once

#include <string_view>

namespace hefesto::tapeout::signoff::waiver_codes {
inline constexpr std::string_view kTooLarge = "TAPEOUT-SIGNOFF-501";
inline constexpr std::string_view kTooMany = "TAPEOUT-SIGNOFF-502";
inline constexpr std::string_view kReason = "TAPEOUT-SIGNOFF-503";
inline constexpr std::string_view kMalformed = "TAPEOUT-SIGNOFF-504";
inline constexpr std::string_view kRefused = "TAPEOUT-SIGNOFF-505";
inline constexpr std::string_view kUnknownId = "TAPEOUT-SIGNOFF-506";
}  // namespace hefesto::tapeout::signoff::waiver_codes
