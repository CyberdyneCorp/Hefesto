// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// File > "New Project…" (board docs/design/mockups/Onboarding.dc.html pin 7;
// openspec/changes/m13-operations task 15.3; capability
// hefesto-onboarding-and-help, requirement "New-project wizard"). A native
// addition: Magic's File menu has no such item. Its script is not Tcl: the
// window opens the New Project wizard for it (onboarding_wizard_window.hpp),
// and the wizard's Create issues `project new …`.
//
// Owner: SHELL (openspec/changes/m13-operations/design.md D3).

#pragma once

#include <string_view>

#include "hefesto/shell/menu_bar_model.hpp"

namespace hefesto::shell::onboarding {

inline constexpr std::string_view kNewProjectLabel = "New Project…";
inline constexpr std::string_view kNewProjectScript = "hefesto::new_project";

/// Adds File > "New Project…" as the first item of the File menu; no
/// change when the bar has no File menu or already has the item.
void add_new_project_item(MenuBarView& view);

}  // namespace hefesto::shell::onboarding
