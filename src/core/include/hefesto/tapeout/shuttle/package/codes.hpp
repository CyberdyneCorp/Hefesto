// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Constants of the PACKAGE codes TAPEOUT-SHUTTLE-300..399
// (src/core/src/tapeout/shuttle/package/codes.inc,
// docs/diagnostics/codes/tapeout.md section SHUTTLE).
//
// Owner: PACKAGE.

#pragma once

#include <string_view>

namespace hefesto::tapeout::shuttle::package_codes {

inline constexpr std::string_view kPathRule = "TAPEOUT-SHUTTLE-300";
inline constexpr std::string_view kPlaceholder = "TAPEOUT-SHUTTLE-301";
inline constexpr std::string_view kTargetRefused = "TAPEOUT-SHUTTLE-302";
inline constexpr std::string_view kSymlink = "TAPEOUT-SHUTTLE-303";
inline constexpr std::string_view kWriteFailed = "TAPEOUT-SHUTTLE-304";
inline constexpr std::string_view kStaleFile = "TAPEOUT-SHUTTLE-305";
inline constexpr std::string_view kManifestLimit = "TAPEOUT-SHUTTLE-306";
inline constexpr std::string_view kZipEntries = "TAPEOUT-SHUTTLE-307";
inline constexpr std::string_view kZipSize = "TAPEOUT-SHUTTLE-308";
inline constexpr std::string_view kZipFailed = "TAPEOUT-SHUTTLE-309";
inline constexpr std::string_view kTopMissing = "TAPEOUT-SHUTTLE-310";
inline constexpr std::string_view kTopRule = "TAPEOUT-SHUTTLE-311";
inline constexpr std::string_view kSlot = "TAPEOUT-SHUTTLE-312";
inline constexpr std::string_view kIdentificationCell = "TAPEOUT-SHUTTLE-313";
inline constexpr std::string_view kDraft = "TAPEOUT-SHUTTLE-314";
inline constexpr std::string_view kViewFailed = "TAPEOUT-SHUTTLE-315";
inline constexpr std::string_view kPortNoClass = "TAPEOUT-SHUTTLE-316";
inline constexpr std::string_view kBusBits = "TAPEOUT-SHUTTLE-317";
inline constexpr std::string_view kGlPowerPins = "TAPEOUT-SHUTTLE-318";
inline constexpr std::string_view kGlUnreadable = "TAPEOUT-SHUTTLE-319";
inline constexpr std::string_view kMissingFile = "TAPEOUT-SHUTTLE-320";
inline constexpr std::string_view kTopMismatch = "TAPEOUT-SHUTTLE-321";
inline constexpr std::string_view kForbiddenLayer = "TAPEOUT-SHUTTLE-322";
inline constexpr std::string_view kDatabaseUnit = "TAPEOUT-SHUTTLE-323";
inline constexpr std::string_view kLayoutUnreadable = "TAPEOUT-SHUTTLE-324";
inline constexpr std::string_view kCopySource = "TAPEOUT-SHUTTLE-325";
inline constexpr std::string_view kOptionalSkipped = "TAPEOUT-SHUTTLE-326";
inline constexpr std::string_view kCancelled = "TAPEOUT-SHUTTLE-327";
inline constexpr std::string_view kWrapperName = "TAPEOUT-SHUTTLE-328";
inline constexpr std::string_view kLayoutFormat = "TAPEOUT-SHUTTLE-329";
inline constexpr std::string_view kFillStale = "TAPEOUT-SHUTTLE-332";
inline constexpr std::string_view kForbiddenUnresolved = "TAPEOUT-SHUTTLE-330";
inline constexpr std::string_view kScanLimit = "TAPEOUT-SHUTTLE-331";

}  // namespace hefesto::tapeout::shuttle::package_codes
