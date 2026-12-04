// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Constants of the DIGITAL-* diagnostic codes (src/core/src/digital/codes.cpp,
// docs/diagnostics/codes/digital.md; openspec/changes/m10-digital-flow
// design.md D19). A code raised by a Q-DIGITAL row carries that row's number.
//
// Owner: SCAFFOLD.

#pragma once

#include <string_view>

namespace hefesto::digital::codes {

// DIGITAL-BLOCK (capability digital-flow-block-import).
inline constexpr std::string_view kNoLef = "DIGITAL-BLOCK-001";
inline constexpr std::string_view kBadManifest = "DIGITAL-BLOCK-002";
inline constexpr std::string_view kPathOutside = "DIGITAL-BLOCK-003";
inline constexpr std::string_view kAbstractOnly = "DIGITAL-BLOCK-004";
inline constexpr std::string_view kNoLefMacro = "DIGITAL-BLOCK-005";
inline constexpr std::string_view kNoGdsTop = "DIGITAL-BLOCK-006";
inline constexpr std::string_view kMismatch = "DIGITAL-BLOCK-007";
inline constexpr std::string_view kBlockEdit = "DIGITAL-BLOCK-008";
inline constexpr std::string_view kAttachmentHash = "DIGITAL-BLOCK-009";
inline constexpr std::string_view kPreprocessor = "DIGITAL-BLOCK-010";
inline constexpr std::string_view kDesktopOnly = "DIGITAL-BLOCK-011";
inline constexpr std::string_view kShadowed = "DIGITAL-BLOCK-012";
inline constexpr std::string_view kBadName = "DIGITAL-BLOCK-013";
inline constexpr std::string_view kUpdateStopped = "DIGITAL-BLOCK-014";
inline constexpr std::string_view kUnlabelledPin = "DIGITAL-BLOCK-015";
inline constexpr std::string_view kSubcellClash = "DIGITAL-BLOCK-016";
inline constexpr std::string_view kOtherPdk = "DIGITAL-BLOCK-017";
inline constexpr std::string_view kBlockLimit = "DIGITAL-BLOCK-018";

// DIGITAL-PLACE (capability digital-flow-mixed-signal).
inline constexpr std::string_view kOffGrid = "DIGITAL-PLACE-001";
inline constexpr std::string_view kBadOrientation = "DIGITAL-PLACE-002";
inline constexpr std::string_view kHaloIntrusion = "DIGITAL-PLACE-003";
inline constexpr std::string_view kSupplyUnconnected = "DIGITAL-PLACE-004";
inline constexpr std::string_view kSupplyWrongNet = "DIGITAL-PLACE-005";
inline constexpr std::string_view kSupplyShort = "DIGITAL-PLACE-006";
inline constexpr std::string_view kConnectionsChanged = "DIGITAL-PLACE-007";
inline constexpr std::string_view kPdnPairing = "DIGITAL-PLACE-031";
inline constexpr std::string_view kStrapBend = "DIGITAL-PLACE-034";

// DIGITAL-CONFIG (capability digital-flow-run).
inline constexpr std::string_view kConfigParse = "DIGITAL-CONFIG-001";
inline constexpr std::string_view kConfigSeveral = "DIGITAL-CONFIG-002";
inline constexpr std::string_view kConfigType = "DIGITAL-CONFIG-003";
inline constexpr std::string_view kConfigUnknownKey = "DIGITAL-CONFIG-004";
inline constexpr std::string_view kConfigReadOnly = "DIGITAL-CONFIG-028";

// DIGITAL-RUN (capability digital-flow-run).
inline constexpr std::string_view kRunDesktopOnly = "DIGITAL-RUN-001";
inline constexpr std::string_view kInstallUnusable = "DIGITAL-RUN-002";
inline constexpr std::string_view kUntestedVersion = "DIGITAL-RUN-003";
inline constexpr std::string_view kPdkMissing = "DIGITAL-RUN-004";
inline constexpr std::string_view kPdkCommit = "DIGITAL-RUN-005";
inline constexpr std::string_view kRunActive = "DIGITAL-RUN-006";
inline constexpr std::string_view kConsent = "DIGITAL-RUN-007";
inline constexpr std::string_view kRoot = "DIGITAL-RUN-008";
inline constexpr std::string_view kHeadless = "DIGITAL-RUN-009";
inline constexpr std::string_view kResumeChanged = "DIGITAL-RUN-010";
inline constexpr std::string_view kRerunDiff = "DIGITAL-RUN-011";
inline constexpr std::string_view kRunLimit = "DIGITAL-RUN-018";
inline constexpr std::string_view kLoginEnv = "DIGITAL-RUN-024";
inline constexpr std::string_view kPdkNotEnabled = "DIGITAL-RUN-025";

// DIGITAL-RESULT (capability digital-flow-results).
inline constexpr std::string_view kMalformedReport = "DIGITAL-RESULT-001";
inline constexpr std::string_view kResultOffGrid = "DIGITAL-RESULT-002";
inline constexpr std::string_view kNoLocation = "DIGITAL-RESULT-003";
inline constexpr std::string_view kDifferentDesigns = "DIGITAL-RESULT-004";
inline constexpr std::string_view kResultLimit = "DIGITAL-RESULT-018";
inline constexpr std::string_view kLayoutDiff = "DIGITAL-RESULT-029";

// DIGITAL-EXPORT (capability digital-flow-mixed-signal).
inline constexpr std::string_view kExportNoGds = "DIGITAL-EXPORT-001";
inline constexpr std::string_view kPreExportError = "DIGITAL-EXPORT-002";
inline constexpr std::string_view kNoPorts = "DIGITAL-EXPORT-003";
inline constexpr std::string_view kPreExportWarning = "DIGITAL-EXPORT-004";
inline constexpr std::string_view kOutputExists = "DIGITAL-EXPORT-005";

}  // namespace hefesto::digital::codes
