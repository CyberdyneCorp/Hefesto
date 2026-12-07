// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes of the manifest reader (group MAN; declared in
// src/core/src/plugin/manifest/codes.inc, documented in
// docs/diagnostics/codes/plugin.md section MAN).
// Owner: MANIFEST (m13-plugins design D3).

#pragma once

#include <string_view>

namespace hefesto::plugin::manifest::codes {

inline constexpr std::string_view kManifestSchema = "PLUGIN-MAN-001";
inline constexpr std::string_view kManifestInvalid = "PLUGIN-MAN-002";
inline constexpr std::string_view kManifestUnknownKey = "PLUGIN-MAN-003";

}  // namespace hefesto::plugin::manifest::codes
