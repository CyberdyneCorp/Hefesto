// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop Sign-off panel (capability tapeout-signoff-checklist
// "Sign-off panel"; board docs/design/mockups/Signoff.dc.html, signed off
// 2026-12-04; openspec/changes/m13-tapeout-signoff/design.md D15, tasks.md
// 16.2, 16.3; Q-TAPEOUT-54, -68, -324):
//
//   Sign-off window
//     profile ▾ · file to check · Run / Cancel · progress
//     summary chip · banners (open layout differs, needs KLayout)
//     checklist table (Result | Sev | Check | Note), run order
//     details: messages and evidence of the selected item
//     markers table (Rule | Cell | Where), virtualised; selecting a marker
//       zooms the canvas to it and highlights it (MarkerOverlay)
//     Waive item… · Waive marker… · Attach… · Open report folder · History ▾
//   Waive and Attach dialogs (reason / report path), run as `signoff waive`
//   and `signoff attach` through the console.
//
// The panel is opened by `signoff panel` (Window > Sign-off, the DRC panel's
// Sign-off row), which the panel's SignoffHost answers. Everything it does
// on disk goes through SignoffPanelSession (toolkit-free) and the `signoff`
// command; this file only builds and refreshes the Raven widgets.
// Raven-free: built from the raven_ui wrappers.
//
// Owner: SHELL (m13-tapeout-signoff round 3).

#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "hefesto/tapeout/signoff/view/marker_overlay.hpp"
#include "hefesto/tapeout/signoff/view/panel_session.hpp"
#include "raven_ui.hpp"
#include "screen_context.hpp"
#include "signoff_tool_runner.hpp"

namespace hefesto::shell::signoff {

class SignoffPanel {
 public:
  using Run = std::function<cmd::CommandResult(const std::string& line)>;
  /// A console line: stdout, or ▲ stderr when `error`.
  using Print = std::function<void(const std::string& text, bool error)>;

  SignoffPanel(ScreenContext& ctx, Run run, Print print);
  ~SignoffPanel();
  SignoffPanel(const SignoffPanel&) = delete;
  SignoffPanel& operator=(const SignoffPanel&) = delete;

  /// Shows the window (built on first use) with the latest run loaded.
  void open();
  /// Once per frame: the worker's progress and end, window closes.
  void sync();
  [[nodiscard]] bool busy() const noexcept { return session_.busy(); }
  [[nodiscard]] tapeout::signoff::SignoffPanelSession& session() noexcept { return session_; }

 private:
  struct Win;  // a window and the widgets the panel updates

  void build();
  void build_header(ui::Box& column);
  void build_checklist(ui::Box& column);
  void build_actions(ui::Box& column);
  void refresh();
  void refresh_rows();
  void refresh_details();
  void refresh_actions();
  void select_item(int row);
  void select_marker(int row);
  void show_markers();
  void run_or_cancel();
  void finished(const tapeout::signoff::FinishedRun& run);
  void open_folder();
  void open_dialog(bool attach, bool marker);
  void commit_dialog();
  void run_line(const std::string& line);
  void close_requested();
  void redraw_markers(const std::optional<db::Rect>& area);

  ScreenContext& ctx_;
  Run run_;
  Print print_;
  DesktopSignoffHost host_;
  tapeout::signoff::SignoffPanelSession session_;
  tapeout::signoff::MarkerOverlay overlay_;
  bool overlay_installed_ = false;
  std::vector<std::string> profiles_;
  std::vector<std::string> history_;
  std::optional<std::size_t> marker_;  // the selected marker of the selected item
  bool dialog_attach_ = false;
  bool dialog_marker_ = false;
  std::unique_ptr<Win> main_;
  std::unique_ptr<Win> dialog_;
};

}  // namespace hefesto::shell::signoff
