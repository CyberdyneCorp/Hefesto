// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Private constants of the MODEL codes (model/codes.inc, TAPEOUT-SIGNOFF-001..099).
//
// Owner: MODEL.

#pragma once

#include <string_view>

namespace hefesto::tapeout::signoff {

namespace profile_codes {
inline constexpr std::string_view kUnknown = "TAPEOUT-SIGNOFF-001";
inline constexpr std::string_view kTooLarge = "TAPEOUT-SIGNOFF-002";
inline constexpr std::string_view kNotJson = "TAPEOUT-SIGNOFF-003";
inline constexpr std::string_view kSchema = "TAPEOUT-SIGNOFF-004";
inline constexpr std::string_view kReservedVariable = "TAPEOUT-SIGNOFF-005";
inline constexpr std::string_view kVariable = "TAPEOUT-SIGNOFF-006";
inline constexpr std::string_view kSemantic = "TAPEOUT-SIGNOFF-007";
}  // namespace profile_codes

namespace run_codes {
inline constexpr std::string_view kStopped = "TAPEOUT-SIGNOFF-010";
inline constexpr std::string_view kCancelled = "TAPEOUT-SIGNOFF-011";
inline constexpr std::string_view kNotAvailable = "TAPEOUT-SIGNOFF-012";
inline constexpr std::string_view kInputUnreadable = "TAPEOUT-SIGNOFF-013";
inline constexpr std::string_view kInputCorrupt = "TAPEOUT-SIGNOFF-014";
}  // namespace run_codes

}  // namespace hefesto::tapeout::signoff
