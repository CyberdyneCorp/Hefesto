// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The m13-operations menu items (ops_menu.hpp). Owner: SHELL.

#include "ops_menu.hpp"

#include <algorithm>
#include <string>
#include <utility>

#include "onboarding_menu.hpp"

namespace hefesto::shell::operations {

void add_ops_menu_items(MenuBarView& view) {
  onboarding::add_new_project_item(view);
  for (MenuBarMenu& menu : view.menus) {
    if (menu.pdk || menu.title != "Options") continue;
    const bool present = std::any_of(menu.items.begin(), menu.items.end(),
                                     [](const MenuBarItem& i) { return i.script == kPrivacySettingsScript; });
    if (present) return;
    MenuBarItem item;
    item.label = std::string{kPrivacySettingsLabel};
    item.script = std::string{kPrivacySettingsScript};
    menu.items.push_back(std::move(item));
    return;
  }
}

}  // namespace hefesto::shell::operations
