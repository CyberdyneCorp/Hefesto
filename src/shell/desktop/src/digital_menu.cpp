// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Digital menu (digital_menu.hpp). Owner: SHELL.

#include "hefesto/shell/digital_menu.hpp"

#include <algorithm>
#include <string>
#include <utility>

#include "hefesto/shell/digital_import_model.hpp"

namespace hefesto::shell::digital {

namespace {

MenuBarItem action(std::string_view label, std::string_view script) {
  MenuBarItem item;
  item.label = std::string{label};
  item.script = std::string{script};
  return item;
}

}  // namespace

MenuBarMenu digital_menu(const DigitalMenuInputs& inputs) {
  MenuBarMenu menu;
  menu.title = std::string{kDigitalMenuTitle};
  menu.items.push_back(action("Blocks", kBlocksPanelScript));
  MenuBarItem import = action("Import Block…", kImportBlockScript);
  if (inputs.ipad) {
    import.enabled = false;
    import.tooltip = desktop_only_import_text();
  }
  menu.items.push_back(std::move(import));
  MenuBarItem place = action("Place Block…", kPlaceBlockScript);
  place.enabled = inputs.has_blocks;
  menu.items.push_back(std::move(place));
  menu.items.push_back(action("Supply…", kSupplyPanelScript));
  MenuBarItem separator;
  separator.kind = MenuBarItem::Kind::separator;
  menu.items.push_back(std::move(separator));
  MenuBarItem halo;
  halo.kind = MenuBarItem::Kind::check;
  halo.label = "Show Halo";
  halo.variable = std::string{kDigitalHaloVariable};
  halo.checked = inputs.halo_shown;
  menu.items.push_back(std::move(halo));
  return menu;
}

void add_digital_menu(MenuBarView& view, const DigitalMenuInputs& inputs) {
  const auto existing = std::find_if(view.menus.begin(), view.menus.end(), [](const MenuBarMenu& m) {
    return !m.pdk && m.title == kDigitalMenuTitle;
  });
  if (existing != view.menus.end()) {
    *existing = digital_menu(inputs);
    return;
  }
  const std::size_t at = std::min(view.divider, view.menus.size());
  view.menus.insert(view.menus.begin() + static_cast<std::ptrdiff_t>(at), digital_menu(inputs));
  view.divider = at + 1;
}

bool is_digital_action(std::string_view script) {
  return script == kBlocksPanelScript || script == kImportBlockScript || script == kPlaceBlockScript ||
         script == kSupplyPanelScript;
}

}  // namespace hefesto::shell::digital
