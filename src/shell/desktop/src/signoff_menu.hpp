// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Window > Sign-off (capability tapeout-signoff-checklist "Sign-off panel";
// openspec/changes/m13-tapeout-signoff/design.md D15, tasks.md 16.2): the
// menu entry that opens the Sign-off panel, appended to Magic's Window menu
// after its last entry. The DRC panel's "Sign-off" row opens the same panel
// with the same script word.
//
// Owner: SHELL (m13-tapeout-signoff round 3).

#pragma once

#include <string_view>

#include "hefesto/shell/menu_bar_model.hpp"

namespace hefesto::shell::signoff {

inline constexpr std::string_view kSignoffPanelLabel = "Sign-off";
/// The core command that opens the panel through the host (Q-TAPEOUT-324),
/// so the menu runs it like any other menu script and the console logs it.
inline constexpr std::string_view kSignoffPanelScript = "signoff panel";

/// Appends Window > Sign-off once (the Window menu of Magic's wrapper).
void add_signoff_menu_item(MenuBarView& view);

}  // namespace hefesto::shell::signoff
