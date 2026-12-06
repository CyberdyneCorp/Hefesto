// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Constants of the OPS-UPDATE codes (src/core/src/ops/update/codes.inc,
// docs/diagnostics/codes/ops.md section UPDATE).
//
// Owner: UPDATE.

#pragma once

#include <string_view>

namespace hefesto::ops::update::codes {

inline constexpr std::string_view kManifestTooLarge = "OPS-UPDATE-001";
inline constexpr std::string_view kSignatureLine = "OPS-UPDATE-002";
inline constexpr std::string_view kUnknownKey = "OPS-UPDATE-003";
inline constexpr std::string_view kBadSignature = "OPS-UPDATE-004";
inline constexpr std::string_view kManifestJson = "OPS-UPDATE-005";
inline constexpr std::string_view kTooManyArtifacts = "OPS-UPDATE-006";
inline constexpr std::string_view kSchema = "OPS-UPDATE-007";
inline constexpr std::string_view kNotNewer = "OPS-UPDATE-008";
inline constexpr std::string_view kStale = "OPS-UPDATE-009";
inline constexpr std::string_view kNoArtifact = "OPS-UPDATE-010";
inline constexpr std::string_view kTampered = "OPS-UPDATE-011";
inline constexpr std::string_view kNoCrypto = "OPS-UPDATE-012";
inline constexpr std::string_view kUsage = "OPS-UPDATE-013";
inline constexpr std::string_view kStateMalformed = "OPS-UPDATE-014";
inline constexpr std::string_view kWrongChannel = "OPS-UPDATE-015";

}  // namespace hefesto::ops::update::codes
