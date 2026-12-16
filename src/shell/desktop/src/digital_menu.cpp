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

MenuBarItem separator() {
  MenuBarItem item;
  item.kind = MenuBarItem::Kind::separator;
  return item;
}

constexpr std::string_view kRunUnavailable =
    "◆ DIGITAL-RUN-001 Running LibreLane is available only in the desktop app on Linux and macOS.";
constexpr std::string_view kExportUnavailable =
    "◆ DIGITAL-BLOCK-011 Exporting macro packages is available only in the desktop app on Linux and macOS.";

MenuBarItem desktop_only(MenuBarItem item, bool ipad, std::string_view reason) {
  if (ipad) {
    item.enabled = false;
    item.tooltip = std::string{reason};
  }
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
  menu.items.push_back(separator());
  // Round 3: the run and results items (Q-DIGITAL-33).
  menu.items.push_back(action("Flow Designs…", kFlowDesignsScript));
  menu.items.push_back(action("Installations…", kFlowInstallationsScript));
  menu.items.push_back(desktop_only(action("Run…", kFlowRunScript), inputs.ipad, kRunUnavailable));
  menu.items.push_back(action("Runs…", kRunsWindowScript));
  menu.items.push_back(action("Compare Runs…", kCompareRunsScript));
  menu.items.push_back(desktop_only(action("Export Macro…", kExportMacroScript), inputs.ipad, kExportUnavailable));
  menu.items.push_back(separator());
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

std::vector<std::pair<std::string_view, std::string_view>> digital_window_actions() {
  return {{kBlocksPanelScript, "Blocks"},
          {kImportBlockScript, "Import Block"},
          {kPlaceBlockScript, "Place Block"},
          {kSupplyPanelScript, "Supply"},
          {kFlowDesignsScript, "Flow Designs"},
          {kFlowInstallationsScript, "Installations"},
          {kFlowRunScript, "Run"},
          {kRunsWindowScript, "Runs"},
          {kCompareRunsScript, "Compare Runs"},
          {kExportMacroScript, "Export Macro"}};
}

bool is_digital_action(std::string_view script) {
  const auto actions = digital_window_actions();
  return std::any_of(actions.begin(), actions.end(), [script](const auto& a) { return a.first == script; });
}

}  // namespace hefesto::shell::digital
