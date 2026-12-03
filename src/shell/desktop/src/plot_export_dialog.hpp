// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Export Image dialog, File > "Export Image…" (board
// docs/design/mockups/PlotExport.dc.html; model
// hefesto/shell/plot_export_model.hpp; openspec/changes/m10-plot-route
// tasks 13.2, design D17). A non-modal utility window kept above the layout
// window, as the PCell dialog. Export runs the plan's console lines through
// `run` (the project's interpreter; each line and its result are echoed in
// the console and logged), or writes the PNG through the view export and
// echoes the comment line. The export is a job of the dialog's
// PlotRouteJobHost: `pump` (the window's frame pump) draws frames between
// the lines and while the plot reports, and the PNG file is written on a
// worker thread, so the running card's Stop takes a click during the
// export; it sets the interrupt token (as Ctrl-C), which the plot writers
// poll. Closing the dialog during an export stops it and closes after.
// Raven-free: built from the raven_ui wrappers.
//
// Owner: SHELL (openspec/changes/m10-plot-route/design.md D3).

#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "hefesto/shell/plot_export_model.hpp"
#include "hefesto/shell/plot_route_job_host.hpp"
#include "raven_ui.hpp"
#include "screen_context.hpp"

namespace hefesto::shell {

class PlotExportDialog {
 public:
  using Run = std::function<cmd::CommandResult(const std::string& line)>;
  /// Draws a frame from inside the export (the window's script pump).
  using Pump = std::function<void()>;

  PlotExportDialog(ScreenContext& ctx, Run run, Pump pump);
  ~PlotExportDialog();
  PlotExportDialog(const PlotExportDialog&) = delete;
  PlotExportDialog& operator=(const PlotExportDialog&) = delete;

  /// Opens the dialog for the current layout window (or raises it).
  void open();
  /// Between frames: closes the window when asked to.
  void sync();
  [[nodiscard]] bool is_open() const noexcept { return window_ != nullptr; }
  [[nodiscard]] const ui::Window* window() const noexcept { return window_.get(); }
  /// An export runs.
  [[nodiscard]] bool busy() const noexcept { return jobs_.busy(); }

 private:
  void build();
  void add_format_row(ui::Box& column);
  void add_area_rows(ui::Box& column);
  void add_size_rows(ui::Box& column);
  void add_file_rows(ui::Box& column);
  void add_progress_and_buttons(ui::Box& column);
  void update();
  void choose_file();
  void export_now();
  cmd::CommandResult export_png(const PngExport& png);
  void request_close();
  [[nodiscard]] ui::Label row_key(std::string_view text) const;

  ScreenContext& ctx_;
  Run run_;
  PlotRouteJobHost jobs_;
  std::unique_ptr<ui::Window> window_;
  bool close_requested_ = false;
  PlotExportInput input_;
  PlotExportForm form_;
  PlotExportRun job_;
  std::string status_;  // the last export's result line

  std::vector<std::unique_ptr<ui::Button>> format_buttons_;
  std::unique_ptr<ui::Button> box_button_;
  std::unique_ptr<ui::Button> cell_button_;
  std::unique_ptr<ui::TextInput> layers_;
  std::unique_ptr<ui::TextInput> width_;
  std::unique_ptr<ui::TextInput> png_width_;
  std::unique_ptr<ui::TextInput> png_height_;
  std::unique_ptr<ui::TextInput> file_;
  std::unique_ptr<ui::Button> choose_;
  std::unique_ptr<ui::Button> cancel_;
  std::unique_ptr<ui::Button> export_;
  std::unique_ptr<ui::Button> stop_;
  std::vector<ui::Label> labels_;  // fixed keys
  std::optional<ui::Label> whole_window_;
  std::optional<ui::Label> size_text_;
  std::optional<ui::Label> size_note_;
  std::optional<ui::Label> note_;
  std::optional<ui::Label> command_;
  std::optional<ui::Label> error_;
  std::optional<ui::Label> progress_;
  std::optional<ui::Box> width_row_;
  std::optional<ui::Box> size_row_;
  std::optional<ui::Box> progress_row_;
};

}  // namespace hefesto::shell
