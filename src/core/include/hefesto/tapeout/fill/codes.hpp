// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Names of the TAPEOUT-FILLGEN and TAPEOUT-DENSITY diagnostic codes (design
// D19; rows in src/core/src/tapeout/fill/codes.inc, documented in
// docs/diagnostics/codes/tapeout.md).
//
// Owner: SCAFFOLD (each workstream adds the constants of its rows).

#pragma once

#include <string_view>

namespace hefesto::tapeout::fill::codes {

inline constexpr std::string_view kNoRecipe = "TAPEOUT-FILLGEN-001";
inline constexpr std::string_view kInvalidRecipeFile = "TAPEOUT-FILLGEN-002";
inline constexpr std::string_view kFillLimit = "TAPEOUT-FILLGEN-003";
inline constexpr std::string_view kOffOriginClamp = "TAPEOUT-FILLGEN-004";
inline constexpr std::string_view kVendorAbstract = "TAPEOUT-FILLGEN-005";
inline constexpr std::string_view kFillCancelled = "TAPEOUT-FILLGEN-006";
inline constexpr std::string_view kWindowBelowMinimum = "TAPEOUT-FILLGEN-007";
inline constexpr std::string_view kFillStale = "TAPEOUT-FILLGEN-008";
inline constexpr std::string_view kFillWrite = "TAPEOUT-FILLGEN-009";
inline constexpr std::string_view kGfDiffPolyFill = "TAPEOUT-FILLGEN-010";
inline constexpr std::string_view kNoFillUse = "TAPEOUT-FILLGEN-011";

inline constexpr std::string_view kLayoutTooSmall = "TAPEOUT-DENSITY-001";
inline constexpr std::string_view kInvalidRuleFile = "TAPEOUT-DENSITY-002";
inline constexpr std::string_view kBoundaryFallback = "TAPEOUT-DENSITY-003";
inline constexpr std::string_view kIhpBoundaryMismatch = "TAPEOUT-DENSITY-004";
inline constexpr std::string_view kDensityViolation = "TAPEOUT-DENSITY-005";
inline constexpr std::string_view kUnmergedVerdict = "TAPEOUT-DENSITY-006";
inline constexpr std::string_view kDensityLimit = "TAPEOUT-DENSITY-007";
inline constexpr std::string_view kNativeNotSignoff = "TAPEOUT-DENSITY-008";
inline constexpr std::string_view kDensityCancelled = "TAPEOUT-DENSITY-009";
inline constexpr std::string_view kDensityWrite = "TAPEOUT-DENSITY-010";
inline constexpr std::string_view kNoRuleSet = "TAPEOUT-DENSITY-011";

}  // namespace hefesto::tapeout::fill::codes
