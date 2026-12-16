// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Private constants of the LAYERS codes (layers/codes.inc, TAPEOUT-SIGNOFF-210..249).
//
// Owner: LAYERS.

#pragma once

#include <string_view>

namespace hefesto::tapeout::signoff::layers_codes {
inline constexpr std::string_view kLypMissing = "TAPEOUT-SIGNOFF-210";
inline constexpr std::string_view kTooLarge = "TAPEOUT-SIGNOFF-211";
inline constexpr std::string_view kTooManyEntries = "TAPEOUT-SIGNOFF-212";
inline constexpr std::string_view kInvalidLayer = "TAPEOUT-SIGNOFF-220";
inline constexpr std::string_view kForbiddenLayer = "TAPEOUT-SIGNOFF-221";
inline constexpr std::string_view kDroppedType = "TAPEOUT-SIGNOFF-222";
inline constexpr std::string_view kRenamed = "TAPEOUT-SIGNOFF-223";
inline constexpr std::string_view kUnreadLayer = "TAPEOUT-SIGNOFF-224";
inline constexpr std::string_view kFindingNotApplicable = "TAPEOUT-SIGNOFF-225";
}  // namespace hefesto::tapeout::signoff::layers_codes
