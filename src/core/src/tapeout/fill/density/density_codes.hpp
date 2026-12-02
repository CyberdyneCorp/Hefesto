// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The diagnostic codes the density module reports (rows in
// tapeout/fill/codes.inc; openspec/changes/m13-tapeout-fill design D19).
//
// Owner: COVERAGE, RULES.

#pragma once

#include <string_view>

namespace hefesto::tapeout::fill::density_codes {

/// The layout is smaller than 700 µm x 700 µm (the script's text).
inline constexpr std::string_view kTooSmall = "TAPEOUT-DENSITY-001";
/// An input limit was reached (Q-TAPEOUT-46).
inline constexpr std::string_view kLimit = "TAPEOUT-DENSITY-007";
/// Cancelled; nothing was produced. Design D19 has no density cancellation
/// code, so the fill one is used until one is added.
inline constexpr std::string_view kCancelled = "TAPEOUT-FILLGEN-006";

}  // namespace hefesto::tapeout::fill::density_codes
