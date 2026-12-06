// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// File > "New Project…" (onboarding_menu.hpp). Owner: SHELL.

#include "onboarding_menu.hpp"

#include <algorithm>
#include <string>
#include <utility>

namespace hefesto::shell::onboarding {

void add_new_project_item(MenuBarView& view) {
  for (MenuBarMenu& menu : view.menus) {
    if (menu.pdk || menu.title != "File") continue;
    const bool present = std::any_of(menu.items.begin(), menu.items.end(),
                                     [](const MenuBarItem& i) { return i.script == kNewProjectScript; });
    if (present) return;
    MenuBarItem item;
    item.label = std::string{kNewProjectLabel};
    item.script = std::string{kNewProjectScript};
    menu.items.insert(menu.items.begin(), std::move(item));
    return;
  }
}

}  // namespace hefesto::shell::onboarding
