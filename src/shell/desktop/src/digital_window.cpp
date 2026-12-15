// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M10 digital-flow screens of the main window (openspec/changes/
// m10-digital-flow tasks 7.2, 7.3; design D13, D14): the Digital menu's
// window actions (Blocks, Import Block…, Place Block…, Supply…) open the
// block screens (digital_screens.hpp); their edits run through
// run_script_action, so each line and its result are echoed in the console
// and logged. Built in build_m4, synced in refresh_m4.
//
// Owner: SHELL (openspec/changes/m10-digital-flow/design.md D3).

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
}

void MainWindow::teardown_m10_digital() { digital_screens_.reset(); }

void MainWindow::refresh_m10_digital() {
  if (digital_screens_) digital_screens_->sync();
}

bool MainWindow::choose_m10_digital_item(const MenuBarItem& item) {
  return digital::is_digital_action(item.script) && digital_screens_ && digital_screens_->choose(item.script);
}

}  // namespace hefesto::shell
