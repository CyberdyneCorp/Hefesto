// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M10 digital-flow screens of the main window (openspec/changes/
// m10-digital-flow tasks 7.2, 7.3; design D13, D14): the Digital menu's
// window actions (Blocks, Import Block…, Place Block…, Supply…; round 3:
// Flow Designs…, Installations…, Run…, Runs…, Compare Runs…, Export
// Macro…) open the screens (digital_screens.hpp, digital_flow_screens.hpp),
// and are registered as commands of the same names; their edits run through
// run_script_action, so each line and its result are echoed in the console
// and logged. Built in build_m4, synced in refresh_m4.
//
// Owner: SHELL (openspec/changes/m10-digital-flow/design.md D3).

#include <cstdio>
#include <string>

#include "hefesto/cmd/context.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/shell/digital_menu.hpp"
#include "main_window.hpp"

namespace hefesto::shell {

void MainWindow::build_m10_digital() {
  digital_screens_ = std::make_unique<digital::DigitalScreens>(
      ctx_, [this](const std::string& line) { return run_script_action(line); },
      [this](const std::string& text, bool error) {
        console_.add_item(text);
        console_.scroll_to_end();
        if (tcl_console_) tcl_console_->transcript().add(error ? ConsoleLineKind::err : ConsoleLineKind::out, text);
      });
  // Round 3 (Q-DIGITAL-105): each window action is also a command of the same
  // name, so a script (and the desktop window smoke test) opens the window as
  // the menu does.
  for (const auto& [script, label] : digital::digital_window_actions()) {
    const std::string name{script};
    const std::string opened = std::string{label} + " window opened";
    const auto added = ctx_.core.registry().add(
        {name, name, "Opens the Digital menu's " + std::string{label} + " window (as the menu item does).",
         [this, name, opened](cmd::CommandContext&, const cmd::Invocation&) {
           if (!digital_screens_ || !digital_screens_->choose(name)) {
             return cmd::CommandResult::failure(diag::make(diag::codes::kCmdSession, name + ": no desktop window"));
           }
           window_.request_redraw();
           return cmd::CommandResult::success(opened);
         }});
    if (added) std::fprintf(stderr, "hefesto: the %s command is already registered\n", name.c_str());
  }
}

void MainWindow::teardown_m10_digital() { digital_screens_.reset(); }

void MainWindow::refresh_m10_digital() {
  if (!digital_screens_) return;
  digital_screens_->sync();
  if (digital_screens_->busy()) window_.request_redraw();  // a job or a watched run: keep frames coming
}

bool MainWindow::choose_m10_digital_item(const MenuBarItem& item) {
  return digital::is_digital_action(item.script) && digital_screens_ && digital_screens_->choose(item.script);
}

}  // namespace hefesto::shell
