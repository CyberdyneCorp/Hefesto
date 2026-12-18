// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The PLUGIN-OVL-* codes of plugin overlay datasets (listed in
// plugin/overlay/codes.inc and docs/diagnostics/codes/plugin.md, section
// OVL). Owner: OVERLAY (openspec/changes/m13-plugins design D3).

#pragma once

#include <string_view>

namespace hefesto::plugin::overlay::codes {

/// A malformed overlay dataset (HF_E_INVALID_ARG).
inline constexpr std::string_view kMalformed = "PLUGIN-OVL-001";
/// A dataset past a cap of Q-PLUGIN-62 (HF_E_LIMIT).
inline constexpr std::string_view kLimit = "PLUGIN-OVL-002";
/// overlay_clear names a dataset the plugin has not published (HF_E_NOT_FOUND).
inline constexpr std::string_view kUnknown = "PLUGIN-OVL-003";

}  // namespace hefesto::plugin::overlay::codes
