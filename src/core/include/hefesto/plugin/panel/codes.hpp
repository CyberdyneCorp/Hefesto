// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The PLUGIN-PANEL-* codes of plugin panels (listed in
// plugin/panel/codes.inc and docs/diagnostics/codes/plugin.md, section
// PANEL). Owner: PANEL (openspec/changes/m13-plugins design D3).

#pragma once

#include <string_view>

namespace hefesto::plugin::panel::codes {

/// A malformed panel tree or panel update (HF_E_INVALID_ARG).
inline constexpr std::string_view kMalformed = "PLUGIN-PANEL-001";
/// A panel tree or update past a cap of design D20 or Q-PLUGIN-60 (HF_E_LIMIT).
inline constexpr std::string_view kLimit = "PLUGIN-PANEL-002";
/// An update names a panel or variable the plugin did not register (HF_E_NOT_FOUND).
inline constexpr std::string_view kUnknown = "PLUGIN-PANEL-003";

}  // namespace hefesto::plugin::panel::codes
