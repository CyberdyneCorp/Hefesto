// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The PLUGIN-FAULT-* codes (declared in plugin/fault/codes.inc, documented in
// docs/diagnostics/codes/plugin.md section FAULT). Owner: FAULT
// (openspec/changes/m13-plugins design D3, D15).

#pragma once

#include <string_view>

namespace hefesto::plugin::fault::codes {

/// Five consecutive faulting callbacks: the plugin is disabled for the
/// session (Q-PLUGIN-20).
inline constexpr std::string_view kDisabled = "PLUGIN-FAULT-001";
/// The previous session ended during a call into a plugin (an open
/// breadcrumb without `clean`, Q-PLUGIN-21).
inline constexpr std::string_view kPreviousSession = "PLUGIN-FAULT-002";
/// The breadcrumb file could not be mapped; this session keeps it in
/// memory only.
inline constexpr std::string_view kNoBreadcrumbFile = "PLUGIN-FAULT-003";

}  // namespace hefesto::plugin::fault::codes
