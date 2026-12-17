// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Private constants of the CMD codes (cmd/codes.inc, TAPEOUT-SIGNOFF-600..649).
//
// Owner: CMD.

#pragma once

#include <string_view>

namespace hefesto::tapeout::signoff::cmd_codes {
inline constexpr std::string_view kUsage = "TAPEOUT-SIGNOFF-601";
inline constexpr std::string_view kTooLong = "TAPEOUT-SIGNOFF-602";
inline constexpr std::string_view kNoRun = "TAPEOUT-SIGNOFF-603";
inline constexpr std::string_view kDelete = "TAPEOUT-SIGNOFF-604";
inline constexpr std::string_view kRewrite = "TAPEOUT-SIGNOFF-605";
inline constexpr std::string_view kNoPanel = "TAPEOUT-SIGNOFF-606";
}  // namespace hefesto::tapeout::signoff::cmd_codes
