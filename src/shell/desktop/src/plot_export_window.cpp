// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M10 plot/route screens of the main window (openspec/changes/m10-plot-route
// tasks 13.2, 13.3, design D17): File > "Export Image…" opens the Export
// Image dialog (plot_export_dialog.hpp) and Options > Maze Router opens and
// closes the maze helper panel (maze_helper_window.cpp). Both run their
// commands through run_script_action, so each line and its result are
// echoed in the console and logged.
//
// Owner: SHELL (openspec/changes/m10-plot-route/design.md D3).

#include "main_window.hpp"

namespace hefesto::shell {

void MainWindow::build_m10_plot_route() {
  plot_export_ = std::make_unique<PlotExportDialog>(
      ctx_, [this](const std::string& line) { return run_script_action(line); });
  maze_helper_ = std::make_unique<MazeHelperPanel>(
      ctx_, [this](const std::string& line) { return run_script_action(line); },
      [this](const std::string& text, bool error) {
        console_.add_item(error ? "▲ " + text : text);
        console_.scroll_to_end();
        if (tcl_console_) tcl_console_->transcript().add(error ? ConsoleLineKind::err : ConsoleLineKind::out, text);
      });
}

void MainWindow::teardown_m10_plot_route() {
  plot_export_.reset();
  maze_helper_.reset();
}

void MainWindow::refresh_m10_plot_route() {
  if (plot_export_) plot_export_->sync();
  if (maze_helper_ && maze_helper_->sync()) set_maze_router_option(false);
}

bool MainWindow::choose_m10_plot_route_item(const MenuBarItem& item) {
  if (item.script == kExportImageScript) {
    if (plot_export_) plot_export_->open();
    return true;
  }
  if (item.script == kMazeRouterCommand && maze_helper_) {
    set_maze_router_option(maze_helper_->toggle());
    return true;
  }
  return false;
}

}  // namespace hefesto::shell
