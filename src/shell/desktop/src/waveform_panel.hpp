// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The waveform viewer card and the testbench panel of the main window
// (DESIGN board docs/design/mockups/Waveforms.dc.html; capability
// simulation-ui-and-crossprobe; openspec/changes/m9-lvs-simulation design
// D23, tasks.md 17.2, Waveforms half), cards over the canvas, top right:
//
//   Waveforms · <job>             Probe  Mode  Fit  Clear  Run set  ✕
//   plot: traces (decimated per pixel column), x ticks with SI prefixes,
//         cursor A (click) and B (secondary click), live traces dashed;
//         since M9 R11 one band per stacked panel (`sim view panel add`),
//         the y axis linear or log (`sim view axis y log`) and placeholder
//         traces (`missing: <vector> [<job>]`) listed in the table only
//   readout: ΔX = …  1/ΔX = …
//   trace table: Trace | A | B | ΔY; selecting a row cross-probes it
//
//   Simulate                                                     ✕
//   notice (engine unavailable, no testbench)
//   testbench table: Testbench | DUT | Corner | Analyses
//   Run  Run corners  Simulate schematic   (each a command line)
//
// The model is WaveformViewer (waveform_model.hpp) and testbench_panel_view
// (sim_simulate.hpp); the panels only draw them and report clicks.
//
// Owner: SHELL (M9 R10).

#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "hefesto/shell/sim_simulate.hpp"
#include "hefesto/shell/waveform_model.hpp"
#include "raven_ui.hpp"
#include "screen_context.hpp"

namespace hefesto::shell {

/// What the waveform card's controls do (the main window's).
struct WaveformPanelActions {
  std::function<void(std::size_t trace)> select;  // a trace row was selected (cross-probe)
  std::function<void()> probe;                     // Probe: add the selected layout or schematic net
  std::function<void()> clear;                     // Clear: remove the traces and highlights
  std::function<void()> close;                     // ✕
  std::function<void()> runset;                    // M9 R11: Run set (the run-set card)
};

class WaveformPanel {
 public:
  WaveformPanel(ScreenContext& ctx, WaveformViewer& viewer, WaveformPanelActions actions);
  [[nodiscard]] ui::Widget& widget() noexcept { return root_; }

  /// Repaints; `job` names the shown job, `notice` a line under the title
  /// (running, no job, the last cross-probe result).
  void refresh(const std::string& job, const std::string& notice);

 private:
  void build_header();
  void build_plot();
  void build_table();
  void reset_rows();
  void paint_plot(ui::Painter& p, float w, float h, const ThemeTokens& t);
  void paint_trace(ui::Painter& p, std::size_t index, float y0, float h, const ThemeTokens& t) const;
  void paint_axis(ui::Painter& p, float w, float h, const ThemeTokens& t) const;
  void paint_cursors(ui::Painter& p, float w, float h, const ThemeTokens& t) const;
  void place_cursor(float x, bool b);
  void cycle_mode();
  [[nodiscard]] std::string cell_text(int row, int column) const;
  std::unique_ptr<ui::Painted> make_button(std::string label, std::string tooltip, std::function<void()> click);

  ScreenContext& ctx_;
  WaveformViewer& viewer_;
  WaveformPanelActions actions_;
  std::string job_;
  std::string notice_text_;
  float plot_width_ = 1.0F;
  ui::Box root_ = ui::Box::vertical();
  ui::Panel background_;
  ui::Box column_ = ui::Box::vertical();
  std::vector<std::unique_ptr<ui::Painted>> painted_;
  std::unique_ptr<ui::Painted> title_;
  std::unique_ptr<ui::Painted> notice_;
  std::unique_ptr<ui::Painted> plot_;
  std::unique_ptr<ui::Painted> readout_;
  std::unique_ptr<ui::Table> table_;
};

/// What the testbench panel's controls do.
struct TestbenchPanelActions {
  std::function<void(const std::string& command)> run;  // an action's command line
  std::function<void()> close;
};

class TestbenchPanel {
 public:
  TestbenchPanel(ScreenContext& ctx, TestbenchPanelActions actions);
  [[nodiscard]] ui::Widget& widget() noexcept { return root_; }
  void refresh(TestbenchPanelView view);

 private:
  ScreenContext& ctx_;
  TestbenchPanelActions actions_;
  TestbenchPanelView view_;
  ui::Box root_ = ui::Box::vertical();
  ui::Panel background_;
  ui::Box column_ = ui::Box::vertical();
  std::vector<std::unique_ptr<ui::Painted>> painted_;
  std::unique_ptr<ui::Painted> notice_;
  std::unique_ptr<ui::Table> table_;
};

}  // namespace hefesto::shell
