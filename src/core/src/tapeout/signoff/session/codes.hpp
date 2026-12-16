// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Private constants of the ENGINE codes (session/codes.inc, TAPEOUT-SIGNOFF-250..299).
//
// Owner: ENGINE.

#pragma once

#include <string_view>

namespace hefesto::tapeout::signoff::session_codes {
inline constexpr std::string_view kTechnology = "TAPEOUT-SIGNOFF-250";
inline constexpr std::string_view kReadBack = "TAPEOUT-SIGNOFF-251";
inline constexpr std::string_view kNoSession = "TAPEOUT-SIGNOFF-252";
inline constexpr std::string_view kCount = "TAPEOUT-SIGNOFF-253";
inline constexpr std::string_view kReport = "TAPEOUT-SIGNOFF-254";
inline constexpr std::string_view kCancelled = "TAPEOUT-SIGNOFF-255";
inline constexpr std::string_view kNoFullStyle = "TAPEOUT-SIGNOFF-256";
inline constexpr std::string_view kAntenna = "TAPEOUT-SIGNOFF-257";
}  // namespace hefesto::tapeout::signoff::session_codes
