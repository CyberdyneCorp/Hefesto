// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The diagnostic codes of the reliability area (design D17), as constants.
// The table rows (severity, summary) are the codes.inc fragments under
// src/core/src/reliability/; docs/diagnostics/codes/reliability.md lists
// them.
//
// Owner: SCAFFOLD (the constants of each topic are its workstream's).

#pragma once

#include <string_view>

namespace hefesto::reliability::codes {

// RULES (reliability-em-rules)
inline constexpr std::string_view kRuleMalformed = "REL-EMR-001";
inline constexpr std::string_view kRuleSchema = "REL-EMR-002";
inline constexpr std::string_view kRuleValue = "REL-EMR-003";
inline constexpr std::string_view kRuleTempOrder = "REL-EMR-004";
inline constexpr std::string_view kRuleThickness = "REL-EMR-005";
inline constexpr std::string_view kRuleOverlap = "REL-EMR-006";
inline constexpr std::string_view kRuleUnavailable = "REL-EMR-007";
inline constexpr std::string_view kRuleUnknownType = "REL-EMR-008";
inline constexpr std::string_view kRuleViaContact = "REL-EMR-009";
inline constexpr std::string_view kRuleAboveTable = "REL-EMR-010";
inline constexpr std::string_view kRuleWidthAdjust = "REL-EMR-011";
inline constexpr std::string_view kRuleNone = "REL-EMR-020";
// SOLVER and IR (reliability-ir-drop)
inline constexpr std::string_view kIrNoSource = "REL-IR-001";
inline constexpr std::string_view kIrBadResistor = "REL-IR-002";
inline constexpr std::string_view kIrFloating = "REL-IR-003";
inline constexpr std::string_view kIrMissingCurrents = "REL-IR-004";
inline constexpr std::string_view kIrNoConvergence = "REL-IR-005";
inline constexpr std::string_view kIrCosimBase = "REL-IR-006";
inline constexpr std::string_view kIrTable = "REL-IR-007";
inline constexpr std::string_view kIrBudget = "REL-IR-010";
inline constexpr std::string_view kIrSummary = "REL-IR-011";
inline constexpr std::string_view kIrMemory = "REL-IR-020";
// DEVCUR
inline constexpr std::string_view kDevcurMalformed = "REL-DEVCUR-001";
// STORE (run folders, setup files)
inline constexpr std::string_view kStoreSetup = "REL-STORE-001";
inline constexpr std::string_view kStoreAppStorage = "REL-STORE-002";
inline constexpr std::string_view kStoreWrite = "REL-STORE-003";
// NETWORK
inline constexpr std::string_view kNetBuild = "REL-NET-001";
// EM (reliability-em-check)
inline constexpr std::string_view kEmZeroWindow = "REL-EM-002";
inline constexpr std::string_view kEmImbalance = "REL-EM-004";
inline constexpr std::string_view kEmWireViolation = "REL-EM-010";
inline constexpr std::string_view kEmCutViolation = "REL-EM-011";
inline constexpr std::string_view kEmWireWarning = "REL-EM-020";
inline constexpr std::string_view kEmCutWarning = "REL-EM-021";
// VIS (reliability-visualization)
inline constexpr std::string_view kVisStale = "REL-VIS-001";
inline constexpr std::string_view kVisNoRun = "REL-VIS-002";
inline constexpr std::string_view kVisUnreadable = "REL-VIS-003";
inline constexpr std::string_view kVisNoTarget = "REL-VIS-004";  // added in R4
// Commands
inline constexpr std::string_view kCmdUsage = "REL-CMD-001";
inline constexpr std::string_view kCmdFile = "REL-CMD-002";
inline constexpr std::string_view kCmdOutput = "REL-CMD-003";
inline constexpr std::string_view kCmdCancelled = "REL-CMD-004";
inline constexpr std::string_view kCmdBusy = "REL-CMD-005";  // added in R3
// Input limits (Q-RELIABILITY-22)
inline constexpr std::string_view kLimitRuleFile = "REL-LIMIT-001";
inline constexpr std::string_view kLimitDeviceMap = "REL-LIMIT-002";
inline constexpr std::string_view kLimitCurrentTable = "REL-LIMIT-003";
inline constexpr std::string_view kLimitSetupFile = "REL-LIMIT-004";
inline constexpr std::string_view kLimitReviewFile = "REL-LIMIT-005";
inline constexpr std::string_view kLimitNetwork = "REL-LIMIT-006";
inline constexpr std::string_view kLimitTimePoints = "REL-LIMIT-007";
inline constexpr std::string_view kLimitRunFile = "REL-LIMIT-008";

}  // namespace hefesto::reliability::codes
