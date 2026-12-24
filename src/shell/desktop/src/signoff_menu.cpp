// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Window > Sign-off (see signoff_menu.hpp). Owner: SHELL (m13-tapeout-signoff).

#include "signoff_menu.hpp"

#include <algorithm>
#include <string>
#include <utility>

namespace hefesto::shell::signoff {

void add_signoff_menu_item(MenuBarView& view) {
  for (MenuBarMenu& menu : view.menus) {
    if (menu.pdk || menu.title != "Window") continue;
    const bool present = std::any_of(menu.items.begin(), menu.items.end(),
                                     [](const MenuBarItem& i) { return i.script == kSignoffPanelScript; });
    if (present) return;
    MenuBarItem item;
    item.label = std::string{kSignoffPanelLabel};
    item.script = std::string{kSignoffPanelScript};
    menu.items.push_back(std::move(item));
    return;
  }
}

}  // namespace hefesto::shell::signoff
