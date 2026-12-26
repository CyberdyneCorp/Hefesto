// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The LVS result browser of the main window (DESIGN board
// docs/design/mockups/LVS-Browser.dc.html; capability lvs-command "Result
// browser", "Cross-probing"; openspec/changes/m9-lvs-simulation design
// D23, tasks.md 17.2), a card over the canvas, top right, opened by the
// LVS status chip:
//
//   LVS · <document>                                 Clear highlights  ✕
//   summary "■ mismatch · 1 of 2 pairs mismatched"
//   not run / running / stale notice
//   [Pairs | comp.out]
//     Pairs: virtual Raven Table (Pair or object | Status | Detail) from
//            LvsBrowser; selecting a net, device, pin or property row
//            cross-probes it (layout highlight, zoom, schematic object);
//            activating a pair or section toggles it
//     comp.out: the raw log, one line per row
//
// Raven-free: built from the raven_ui wrappers.
//
// Owner: SHELL (M9 R9).

#pragma once

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/shell/lvs_browser.hpp"
#include "raven_ui.hpp"
#include "screen_context.hpp"

namespace hefesto::shell {

/// What the card shows besides the rows (refreshed after every command).
struct LvsPanelState {
  LvsBrowserState browser = LvsBrowserState::not_run;
  std::string document;
  bool probed = false;  // a probe highlight is shown
};

/// What the card's controls do (the main window's).
struct LvsPanelActions {
  std::function<void(std::size_t row)> probe;  // a net, device, pin or property row was selected
  std::function<void()> clear;                 // Clear highlights (`lvs probe clear`)
  std::function<void()> close;                 // ✕ (Escape)
};

class LvsPanel {
 public:
  LvsPanel(ScreenContext& ctx, LvsPanelActions actions);
  [[nodiscard]] ui::Widget& widget() noexcept { return root_; }
  [[nodiscard]] LvsBrowser& browser() noexcept { return browser_; }

  /// Repaints with `state`; the rows are reset only when `rows_changed`
  /// (a new result), so the selection survives commands.
  void refresh(const LvsPanelState& state, bool rows_changed);
  void focus() { table_->focus(); }
  /// The block sign-off evidence lines shown under comp.out; takes effect
  /// with the next refresh whose rows change (M10 digital task 13.4).
  void set_evidence(std::vector<std::string> lines) { evidence_ = std::move(lines); }

 private:
  void build_header();
  void build_body();
  void reset_rows();
  void on_row_selected(int row);
  void on_row_activated(int row);
  std::unique_ptr<ui::Painted> make_button(std::string label, std::string tooltip, std::function<bool()> enabled,
                                           std::function<void()> click);

  ScreenContext& ctx_;
  LvsPanelActions actions_;
  LvsBrowser browser_;
  LvsPanelState state_;
  ui::Box root_ = ui::Box::vertical();
  ui::Panel background_;
  ui::Box column_ = ui::Box::vertical();
  ui::Tabs tabs_;
  std::vector<std::unique_ptr<ui::Painted>> painted_;
  std::unique_ptr<ui::Painted> title_;
  std::unique_ptr<ui::Painted> summary_;
  std::unique_ptr<ui::Painted> notice_;
  std::unique_ptr<ui::Table> table_;
  std::unique_ptr<ui::Table> log_;
  std::vector<std::string> log_lines_;
  std::vector<std::string> evidence_;
};

}  // namespace hefesto::shell
