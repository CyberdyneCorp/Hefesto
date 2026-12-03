// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Constants of the scaffold's TAPEOUT-SHUTTLE codes (001-099;
// src/core/src/tapeout/shuttle/codes.inc, docs/diagnostics/codes/tapeout.md
// section SHUTTLE). Each workstream keeps the constants of its own range in
// its own subdirectory.
//
// Owner: SCAFFOLD.

#pragma once

#include <string_view>

namespace hefesto::tapeout::shuttle::codes {

/// A required seal ring cannot be placed: no generator, no matching cell.
inline constexpr std::string_view kSealRingUnavailable = "TAPEOUT-SHUTTLE-001";
/// Required fill cannot be ensured: no generator, no matching cell.
inline constexpr std::string_view kFillUnavailable = "TAPEOUT-SHUTTLE-002";
/// The sign-off checklist is not in this build (stub sign-off port).
inline constexpr std::string_view kSignoffUnavailable = "TAPEOUT-SHUTTLE-003";

}  // namespace hefesto::tapeout::shuttle::codes
