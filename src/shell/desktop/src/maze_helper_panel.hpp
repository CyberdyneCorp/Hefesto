// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The maze helper panel, Options > Maze Router (board
// docs/design/mockups/MazeHelper.dc.html; model
// hefesto/shell/maze_helper_model.hpp; openspec/changes/m10-plot-route
// tasks 13.3, design D15, D17). A non-modal utility window kept above the
// layout window (the board's dock panel; the gap is recorded in
// docs/design/m10-plot-route-ui-conformance.md): the netlist toolbar
// (Load netlist…, Fence, Sort; no Params, Q-LEGACY-54), the Unrouted and
// Routed lists, Route (Interrupt while it runs), Rip up, Verify, Save
// failed… and Load failed…. Every layout command goes through `run` (the
// project's interpreter; echoed in the console and logged). A Route run is
// a job of the panel's PlotRouteJobHost: `pump` (the window's frame pump)
// draws frames between its commands and while one reports, so Interrupt
// takes a click mid-run; the other buttons and the lists wait until the run
// ends, and closing the panel interrupts the run and closes it after.
// Desktop only. Raven-free: built from the raven_ui wrappers.
//
// Owner: SHELL (openspec/changes/m10-plot-route/design.md D3).

#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "hefesto/shell/maze_helper_model.hpp"
#include "hefesto/shell/plot_route_job_host.hpp"
#include "raven_ui.hpp"
#include "screen_context.hpp"

namespace hefesto::shell {

class MazeHelperPanel {
 public:
  using Run = std::function<cmd::CommandResult(const std::string& line)>;
  /// A console line: stdout, or ▲ stderr when `error`.
  using Print = std::function<void(const std::string& text, bool error)>;
  /// Draws a frame from inside a run (the window's script pump).
  using Pump = std::function<void()>;

  MazeHelperPanel(ScreenContext& ctx, Run run, Print print, Pump pump);
  ~MazeHelperPanel();
  MazeHelperPanel(const MazeHelperPanel&) = delete;
  MazeHelperPanel& operator=(const MazeHelperPanel&) = delete;

  /// Options > Maze Router: opens the panel, or closes it when open.
  /// Returns whether it is open afterwards.
  bool toggle();
  /// Between frames: closes the window when asked to (title bar).
  /// True when it was closed now (the menu's check item goes off).
  bool sync();
  [[nodiscard]] bool is_open() const noexcept { return window_ != nullptr; }
  [[nodiscard]] const ui::Window* window() const noexcept { return window_.get(); }
  /// A Route run goes.
  [[nodiscard]] bool busy() const noexcept { return jobs_.busy(); }

 private:
  void build();
  void request_close();
  void add_toolbar(ui::Box& column);
  void add_lists(ui::Box& column);
  void add_footer(ui::Box& column);
  std::unique_ptr<ui::Table> make_list(MazeList which, std::string_view name);
  void refresh();
  void refresh_controls();  // the buttons and lists, from view_ and the job
  void load_netlist();
  void load_failed();
  void save_failed();
  void route_or_interrupt();
  void close();

  ScreenContext& ctx_;
  Run run_;
  Print print_;
  MazeHelperModel model_;
  PlotRouteJobHost jobs_;
  std::unique_ptr<JobMazeHost> host_;
  std::unique_ptr<ui::Window> window_;
  bool close_requested_ = false;

  std::optional<ui::Label> netlist_;
  std::optional<ui::Label> unrouted_title_;
  std::optional<ui::Label> routed_title_;
  std::optional<ui::Label> unrouted_empty_;
  std::optional<ui::Label> routed_empty_;
  std::optional<ui::Label> footer_;
  std::unique_ptr<ui::Table> unrouted_;
  std::unique_ptr<ui::Table> routed_;
  std::unique_ptr<ui::Button> route_;
  std::unique_ptr<ui::Button> interrupt_;
  std::unique_ptr<ui::Button> rip_up_;
  std::unique_ptr<ui::Button> verify_;
  std::vector<std::unique_ptr<ui::Button>> buttons_;  // toolbar, select-all, footer
  MazeHelperView view_;
};

}  // namespace hefesto::shell
