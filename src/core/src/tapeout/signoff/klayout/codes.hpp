// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Private constants of the KLAYOUT codes (klayout/codes.inc, TAPEOUT-SIGNOFF-300..399).
//
// Owner: KLAYOUT.

#pragma once

#include <string_view>

namespace hefesto::tapeout::signoff::klayout_codes {
inline constexpr std::string_view kNeedsDesktop = "TAPEOUT-SIGNOFF-301";
inline constexpr std::string_view kVersion = "TAPEOUT-SIGNOFF-302";
inline constexpr std::string_view kDeckPath = "TAPEOUT-SIGNOFF-303";
inline constexpr std::string_view kTimedOut = "TAPEOUT-SIGNOFF-304";
inline constexpr std::string_view kCancelled = "TAPEOUT-SIGNOFF-305";
inline constexpr std::string_view kExitStatus = "TAPEOUT-SIGNOFF-306";
inline constexpr std::string_view kNoReport = "TAPEOUT-SIGNOFF-307";
inline constexpr std::string_view kImported = "TAPEOUT-SIGNOFF-308";
inline constexpr std::string_view kSidecar = "TAPEOUT-SIGNOFF-309";
inline constexpr std::string_view kMalformedValue = "TAPEOUT-SIGNOFF-310";
inline constexpr std::string_view kTooLarge = "TAPEOUT-SIGNOFF-311";
inline constexpr std::string_view kTooManyItems = "TAPEOUT-SIGNOFF-312";
inline constexpr std::string_view kTooManyCategories = "TAPEOUT-SIGNOFF-313";
inline constexpr std::string_view kStartFailed = "TAPEOUT-SIGNOFF-314";
inline constexpr std::string_view kAttached = "TAPEOUT-SIGNOFF-315";
inline constexpr std::string_view kAttachRefused = "TAPEOUT-SIGNOFF-316";
}  // namespace hefesto::tapeout::signoff::klayout_codes
