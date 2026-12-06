// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Private constants of the XML reader codes (xml/codes.inc, TAPEOUT-SIGNOFF-200..209).
//
// Owner: LAYERS.

#pragma once

#include <string_view>

namespace hefesto::tapeout::signoff::xml::codes {
inline constexpr std::string_view kMalformed = "TAPEOUT-SIGNOFF-200";
inline constexpr std::string_view kDoctype = "TAPEOUT-SIGNOFF-201";
inline constexpr std::string_view kDepth = "TAPEOUT-SIGNOFF-202";
inline constexpr std::string_view kUtf8 = "TAPEOUT-SIGNOFF-203";
inline constexpr std::string_view kEntity = "TAPEOUT-SIGNOFF-204";
}  // namespace hefesto::tapeout::signoff::xml::codes
