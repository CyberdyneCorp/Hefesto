// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M9 R9 (openspec/changes/m9-lvs-simulation design D23, tasks.md 17.2,
// LVS half; DESIGN board docs/design/mockups/LVS-Browser.dc.html): the
// main window's LVS shell.
//
//   - the top bar's status chip (six states, shapes as landed in round 4);
//     activating it opens or closes the result browser (lvs-command "LVS
//     status chip");
//   - the result browser, a card over the canvas (lvs_panel.hpp), rebuilt
//     when a run ends or the shown document changes;
//   - cross-probing: a selected net, device, pin or property row runs
//     `lvs probe net|device|pin <circuit> <name> [<cell>]` (the command
//     scripts use; logged and echoed); its places, drawn after the command
//     by LvsShellLink::sync_probe on the M2 highlight layer (client
//     `lvs-probe`), are zoomed to (`box values ...; findbox zoom`, as the
//     DRC browser does), and its schematic place, when the Schematic tab
//     shows that document, is highlighted there (`schematic hilight ...`);
//     Clear highlights runs `lvs probe clear`;
//   - the Schematic tab's `Run LVS` in the top bar beside Netlist:
//     `lvs -layout <cell> <schematic>` as a typed line;
//   - the Console panel's `lvs` during a run asks to replace it
//     (TclConsole::hold_filter, decision R3-11).
//
// Owner: SHELL (M9 R9).

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/schem/cmd/commands.hpp"
#include "hefesto/shell/digital_export_core_service.hpp"
#include "hefesto/shell/digital_export_model.hpp"
#include "hefesto/shell/lvs_probe.hpp"
#include "lvs_panel.hpp"
#include "main_window.hpp"
#include "screen_paint.hpp"
#include "side_panels.hpp"

namespace hefesto::shell {

void MainWindow::build_lvs_chip(ui::Box& row) {
  TopBarGroup& chips = top_groups_[1];
  auto chip = make_interactive(ctx_, [this](ui::Painter& p, float w, float h, const ThemeTokens& t, bool, bool foc) {
    paint::chip(p, w, h, lvs_link_->chip(), t);
    if (foc) p.stroke(0.0F, 0.0F, w, h, h / 2.0F, 2.0F, t.accent);
  });
  // Wide enough for "■ LVS mismatch (8888)": the bar does not shift.
  const float chip_width = paint::chip_width(ctx_.runtime, StatusChip{StatusKind::error, "LVS mismatch (8888)"});
  chip->set_size(chip_width, static_cast<float>(kChipHeight));
  chips.width += chip_width;
  chips.widgets.push_back(chip.get());
  chip->set_role(ui::Role::button);
  chip->set_accessible_name(lvs_link_->chip().label());
  // The accessible name follows the chip after each post-command update:
  // a run ends inside its `lvs` command, and an edit makes it stale.
  hefesto::ui::state(ctx_.editor()).update_handlers.emplace_back([this, chip_widget = chip.get()](editor::EditorState&) {
    chip_widget->set_accessible_name(lvs_link_->chip().label());
  });
  chip->set_tooltip("LVS status of the shown layout (the lvs command); stale after an edit. Opens the LVS results");
  chip->on_click([this](float, float) { show_lvs_browser(!lvs_visible_); });
  row.add_centered(*chip);
  lvs_chip_ = chip.get();  // M9 R11: its place for scripted captures (report_sim_controls)
  painted_.push_back(std::move(chip));
}

void MainWindow::build_lvs_browser() {
  LvsPanelActions actions;
  actions.probe = [this](std::size_t row) { probe_lvs_row(row); };
  actions.clear = [this] { clear_lvs_probe(); };
  actions.close = [this] { show_lvs_browser(false); };
  lvs_panel_ = std::make_unique<LvsPanel>(ctx_, std::move(actions));
  canvas_->add_overlay(lvs_panel_->widget());
  lvs_panel_->widget().place_top_right(static_cast<float>(kCanvasInset), static_cast<float>(kRulerSize + 52));
  lvs_panel_->widget().set_visible(false);
  // The panel's rows are rebuilt when a run ends (on the command thread).
  lvs_link_->jobs().set_on_end([this](std::string_view, const lvs::LvsResult&) { lvs_result_changed_ = true; });
  // Schematic inputs: an edit of an open schematic makes its runs stale.
  hefesto::ui::state(ctx_.editor()).update_handlers.emplace_back(
      [this](editor::EditorState& ed) { lvs_link_->after_schematic_update(ed.schem); });
  // R3-11 in the Console panel: an `lvs` typed while a run is in progress
  // asks to replace it, as the command bar does (it was held and ran later).
  tcl_console_->hold_filter = [this](const std::string& line) {
    const std::optional<std::string> taken = lvs_link_->intercept(line);
    if (taken) tcl_console_->transcript().add(ConsoleLineKind::info, *taken);
    return taken.has_value();
  };
}

void MainWindow::show_lvs_browser(bool on) {
  lvs_visible_ = on;
  lvs_panel_->widget().set_visible(on);
  if (on) {
    refresh_lvs_browser();
    lvs_panel_->focus();
  }
  window_.request_redraw();
}

void MainWindow::refresh_lvs_browser() {
  if (!lvs_panel_ || !lvs_visible_) return;
  const std::optional<std::string> document = lvs_link_->shown_document();
  const std::string shown = document.value_or(std::string{});
  const bool rows_changed = lvs_result_changed_ || shown != lvs_shown_;
  if (rows_changed) {
    lvs_result_changed_ = false;
    lvs_shown_ = shown;
    const lvs::LvsResult* result = lvs_link_->shown_result();
    if (result != nullptr) {
      lvs_panel_->browser().set_result(shown, lvs::browser_model(*result));
    } else {
      lvs_panel_->browser().clear();
    }
    lvs_panel_->set_evidence(result != nullptr ? lvs_signoff_evidence() : std::vector<std::string>{});
  }
  LvsPanelState state;
  state.document = shown;
  state.browser = lvs_browser_state(lvs_panel_->browser().has_result(), lvs_link_->busy(), lvs_link_->core_chip().state);
  state.probed = lvs_link_->probe_view().active;
  lvs_panel_->refresh(state, rows_changed);
}

std::vector<std::string> MainWindow::lvs_signoff_evidence() {
  // The blocks placed in the edit cell: black-box LVS checks only their pins
  // (digital-flow-mixed-signal "Sign-off evidence", Q-DIGITAL-84).
  digital::CoreMacroExportService evidence{ctx_.editor(), ctx_.core.files(), {}};
  return digital::lvs_evidence_lines(evidence, "");
}

void MainWindow::probe_lvs_row(std::size_t row) {
  const std::optional<std::string> command = lvs_panel_->browser().command(row);
  if (!command) return;
  // The same command as scripts; the post-command update draws its places
  // (LvsShellLink::sync_probe), so they are known when it returns.
  const std::uint64_t before = lvs_link_->probe_view().generation;
  run_line(*command);
  const LvsProbeView view = lvs_link_->probe_view();
  if (view.generation == before || !view.active) return;  // refused: run_line showed why
  set_message(view.areas > 0 ? StatusKind::info : StatusKind::warning, view.message);
  for (const netlist::SchematicRef& ref : view.schematic) {
    if (show_lvs_schematic(ref)) break;
  }
  if (view.zoom) run_line(lvs_zoom_command(*view.zoom));
}

void MainWindow::clear_lvs_probe() {
  run_line(std::string{kLvsProbeClearCommand});
}

bool MainWindow::show_lvs_schematic(const netlist::SchematicRef& ref) {
  // The Schematic tab highlights the object in its document; a place in
  // another schematic opens that file first (M9 R10, `schematic open`).
  const schem::OpenDocument* active = schem::active_document(ctx_.editor().schem);
  if (const auto open = schematic_open_line(ref, active != nullptr ? active->document.path : platform::Path{})) {
    run_line(*open);
    active = schem::active_document(ctx_.editor().schem);
  }
  if (active == nullptr || !same_schematic(ref, active->document.path)) return false;
  const std::vector<std::string> lines = schematic_probe_lines(ref, active->document);
  for (const std::string& line : lines) run_line(line);
  return !lines.empty();
}

MainWindow::TopButton MainWindow::add_lvs_run_button(ui::Box& row) {
  static constexpr std::string_view kLabel = "Run LVS";
  auto button = make_interactive(ctx_, [this](ui::Painter& p, float w, float h, const ThemeTokens& t, bool hov,
                                              bool foc) {
    const bool enabled = schematic_lvs_command().has_value();
    paint::button(p, w, h, kLabel, "", paint::ButtonStyle::secondary,
                  paint::WidgetState{hov && enabled, foc, enabled, false}, t);
  });
  const float width = paint::button_width(ctx_.runtime, kLabel, false);
  button->set_size(width, static_cast<float>(kButtonHeight));
  button->set_role(ui::Role::button);
  button->set_accessible_name(kLabel);
  button->set_tooltip("schematic lvs -layout <cell>: compare the layout cell named like the open schematic "
                      "(else the shown layout) with that schematic, using its PDK's netgen setup");
  button->on_click([this](float, float) {
    if (const std::optional<std::string> line = schematic_lvs_command()) {
      run_typed_line(*line);
      show_lvs_browser(true);
    }
  });
  row.add_centered(*button);
  const TopButton placed{button.get(), width};
  painted_.push_back(std::move(button));
  return placed;
}

std::optional<std::string> MainWindow::schematic_lvs_command() {
  editor::EditorState& ed = ctx_.editor();
  const schem::OpenDocument* active = schem::active_document(ed.schem);
  if (active == nullptr || active->document.kind != schem::FileKind::schematic || active->document.path.empty()) {
    return std::nullopt;
  }
  const std::string stem = active->document.path.stem().string();
  std::string cell = ed.cells.find(stem) != nullptr ? stem : std::string{};
  if (cell.empty()) {
    const view::LayoutWindow* win = ed.windows.current();
    if (win != nullptr && win->root() != nullptr) cell = win->root()->name();
  }
  return schematic_lvs_line(cell, active->document.path.string());
}

}  // namespace hefesto::shell
