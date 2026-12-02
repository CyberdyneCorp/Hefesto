// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Options > Maze Router's check state (openspec/changes/m10-plot-route task
// 13.3): the wrapper's option variable follows the panel, as Magic's check
// item follows its window (tcltk/mazeroute.tcl:668-672).
//
// Owner: SHELL (openspec/changes/m10-plot-route/design.md D3).

#include "hefesto/script/interp.hpp"
#include "main_window.hpp"

namespace hefesto::shell {

void MainWindow::set_maze_router_option(bool open) {
  if (script::Interpreter* interp = ctx_.core.editor().script.interp.get()) {
    (void)interp->set_var("Opts(mazehelper)", cmd::Value{open ? 1 : 0});
  }
  dirty_ = true;
  window_.request_redraw();
}

}  // namespace hefesto::shell
