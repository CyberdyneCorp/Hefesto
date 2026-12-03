// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Private constants of the REPORT codes (report/codes.inc, TAPEOUT-SIGNOFF-550..599).
//
// Owner: REPORT.

#pragma once

#include <string_view>

namespace hefesto::tapeout::signoff::report_codes {

inline constexpr std::string_view kWrite = "TAPEOUT-SIGNOFF-550";
inline constexpr std::string_view kRunId = "TAPEOUT-SIGNOFF-551";
inline constexpr std::string_view kTooLarge = "TAPEOUT-SIGNOFF-552";
inline constexpr std::string_view kResults = "TAPEOUT-SIGNOFF-553";
inline constexpr std::string_view kLatest = "TAPEOUT-SIGNOFF-554";
inline constexpr std::string_view kNoFreeId = "TAPEOUT-SIGNOFF-555";

}  // namespace hefesto::tapeout::signoff::report_codes
