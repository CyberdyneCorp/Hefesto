// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Private constants of the PINS codes (pins/codes.inc, TAPEOUT-SIGNOFF-450..499).
//
// Owner: PINS.

#pragma once

#include <string_view>

namespace hefesto::tapeout::signoff::pin_codes {
inline constexpr std::string_view kNotApplicable = "TAPEOUT-SIGNOFF-450";
inline constexpr std::string_view kRequiredFile = "TAPEOUT-SIGNOFF-451";
inline constexpr std::string_view kUnreadable = "TAPEOUT-SIGNOFF-452";
inline constexpr std::string_view kMissing = "TAPEOUT-SIGNOFF-453";
inline constexpr std::string_view kDimensions = "TAPEOUT-SIGNOFF-454";
inline constexpr std::string_view kExtra = "TAPEOUT-SIGNOFF-455";
inline constexpr std::string_view kLayer = "TAPEOUT-SIGNOFF-456";
inline constexpr std::string_view kVerilogMissing = "TAPEOUT-SIGNOFF-457";
inline constexpr std::string_view kLefMissing = "TAPEOUT-SIGNOFF-458";
inline constexpr std::string_view kUse = "TAPEOUT-SIGNOFF-459";
inline constexpr std::string_view kInputLimit = "TAPEOUT-SIGNOFF-460";
}  // namespace hefesto::tapeout::signoff::pin_codes
