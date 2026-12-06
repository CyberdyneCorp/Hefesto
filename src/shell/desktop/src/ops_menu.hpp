// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The m13-operations menu items (openspec/changes/m13-operations tasks 15.2,
// 15.3; boards Operations.dc.html pin 2 and Onboarding.dc.html pin 7):
// File > "New Project…" (onboarding_menu.hpp) and Options > "Privacy &
// Updates…". Native additions; their scripts are not Tcl: the main window
// opens the screen for them (OpsDesktopScreens::choose).
//
// Owner: SHELL (openspec/changes/m13-operations/design.md D3).

#pragma once

#include <string_view>

#include "hefesto/shell/menu_bar_model.hpp"

namespace hefesto::shell::operations {

inline constexpr std::string_view kPrivacySettingsLabel = "Privacy & Updates…";
inline constexpr std::string_view kPrivacySettingsScript = "hefesto::privacy_settings";

/// Adds File > "New Project…" first in File and Options > "Privacy &
/// Updates…" last in Options. Idempotent; a missing menu is left alone.
void add_ops_menu_items(MenuBarView& view);

}  // namespace hefesto::shell::operations
