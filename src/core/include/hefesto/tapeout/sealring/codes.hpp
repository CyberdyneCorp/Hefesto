// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The TAPEOUT-SEALRING-* codes (openspec/changes/m13-tapeout-sealring
// design.md D9; table in src/core/src/tapeout/sealring/codes.inc, texts in
// docs/diagnostics/codes/tapeout.md) and the scaffold's not-implemented
// answer (CORE-NOTIMPL-011, shared by the four M13 tapeout changes).
//
// Owner: SCAFFOLD (m13-tapeout-sealring).

#pragma once

#include <string_view>

#include "hefesto/diag/diagnostic.hpp"

namespace hefesto::tapeout::sealring::codes {

inline constexpr std::string_view kUsage = "TAPEOUT-SEALRING-001";
inline constexpr std::string_view kUnknownRecipe = "TAPEOUT-SEALRING-002";
inline constexpr std::string_view kSize = "TAPEOUT-SEALRING-003";
inline constexpr std::string_view kMisaligned = "TAPEOUT-SEALRING-004";
inline constexpr std::string_view kTemplateMissing = "TAPEOUT-SEALRING-010";
inline constexpr std::string_view kIhpScripts = "TAPEOUT-SEALRING-011";
inline constexpr std::string_view kOutputExists = "TAPEOUT-SEALRING-020";
inline constexpr std::string_view kSealedExists = "TAPEOUT-SEALRING-021";
inline constexpr std::string_view kProgramRing = "TAPEOUT-SEALRING-030";
inline constexpr std::string_view kLimit = "TAPEOUT-SEALRING-040";
inline constexpr std::string_view kWriteFailed = "TAPEOUT-SEALRING-050";

}  // namespace hefesto::tapeout::sealring::codes

namespace hefesto::tapeout::sealring {

/// CORE-NOTIMPL-011 for `what` (a function or command path declared before
/// its workstream landed it; removed at the M13 exit).
[[nodiscard]] diag::Diagnostic not_implemented(std::string_view what);

}  // namespace hefesto::tapeout::sealring
