// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes SIM-CMD-* (src/core/src/sim/cmd/codes.inc,
// docs/diagnostics/codes/sim.md "SIMCMD").
//
// Owner: SIMCMD.

#pragma once

#include <string_view>

namespace hefesto::sim::cmd_codes {

inline constexpr std::string_view kUsage = "SIM-CMD-001";
inline constexpr std::string_view kAmbiguous = "SIM-CMD-002";
inline constexpr std::string_view kUnknown = "SIM-CMD-003";
inline constexpr std::string_view kBadNumber = "SIM-CMD-004";
inline constexpr std::string_view kTestbench = "SIM-CMD-005";
inline constexpr std::string_view kNoJob = "SIM-CMD-006";
inline constexpr std::string_view kJobFailed = "SIM-CMD-007";
inline constexpr std::string_view kNeedsWindow = "SIM-CMD-008";
inline constexpr std::string_view kEngine = "SIM-CMD-009";
inline constexpr std::string_view kListLimit = "SIM-CMD-010";
inline constexpr std::string_view kSave = "SIM-CMD-011";
inline constexpr std::string_view kRunSet = "SIM-CMD-012";
inline constexpr std::string_view kValue = "SIM-CMD-013";
inline constexpr std::string_view kStore = "SIM-CMD-014";
inline constexpr std::string_view kStoreWarning = "SIM-CMD-015";
/// M9 R11 (R11-DEC-2): `sim opt` until M11 lands simulation-optimization-hooks.
inline constexpr std::string_view kOptBeforeM11 = "SIM-CMD-016";

}  // namespace hefesto::sim::cmd_codes
