// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The main window "Hefesto": the Desktop-Layout screen of the forge design
// system (docs/design/mockups/Desktop-Layout.dc.html; capability
// hefesto-design-system, hefesto-app-ux "Main window layout"):
//
//   top bar 48 px     app mark, cell name + PDK / version / magic-compat,
//                     Layout / Schematic / 3D / Waveforms, DRC / LVS chips,
//                     Open, PDKs, Extract, Simulate, Ask agent
//   tool rail 52 px | left panel 240 px (Layers, Hierarchy) | canvas with
//   rulers, zoom control and minimap (+ Console / Diagnostics, collapsible)
//   | Inspector 284 px (or the PDK manager)
//   command bar 40 px  "%" prompt, input with history, hints
//   status bar 26 px   cursor, box, edit cell, snap/units, message, DRC
//
// M2 (DESIGN boards docs/design/mockups/M2-*.dc.html): the live tool rail
// (Magic's tools plus the Paint, Label and Measure modes), canvas buttons
// and keys through the macro tables (InputRouter), undo/redo in the top bar,
// Tab completion in the command bar, multi-line results summarized in the
// status bar, the selection inspector, paint layer and lock toggles in the
// palette, a Feedback tab, cmd::PromptHost questions as dialogs, and the
// `panel` command that collapses the Layers, Inspector and Console panels.
// M2 round 3: popovers through Raven menus (command history and
// completion, undo history, layer row and orientation menus), clickable
// Feedback rows, the "undo off" chip and "Undid …" status, a Keys tab (the
// key-binding sheet), the color window screen in the right dock, docking
// the side panels left or right (`panel … dock`), F6 focus cycling, and the
// text-field key fixes (TextKeyFilter).
//
// M3 (DESIGN boards docs/design/mockups/M3-DRC-Status and DRC-Browser): the
// live DRC chip with its menu and the status-bar DRC segment (drc::DrcEvents
// and the root cell's error-tile count), the DRC results browser and its
// error-area inspector (`panel drc`), the `drc why` popover at the box, and
// the job-completion notice and Dock progress of the background checker.
//
// Every UI action runs a core command through the Dispatcher (origin `gui`),
// so it is logged and replayable; the window refreshes after every command,
// whatever its origin. Controls of later milestones are present but
// disabled, with a tooltip naming the milestone. Raven-free: built from the
// raven_ui wrappers.

#pragma once

#include <array>
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/prompt.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/shell/editing_models.hpp"
#include "hefesto/shell/command_bar_model.hpp"
#include "hefesto/shell/core_command_sink.hpp"
#include "hefesto/shell/options.hpp"
#include "hefesto/shell/view_commands.hpp"
#include "color_panel.hpp"
#include "drc_panel.hpp"
#include "hefesto/shell/drc_link.hpp"
#include "hefesto/shell/drc_models.hpp"
#include "hefesto/shell/screen_models.hpp"
#include "layout_canvas.hpp"
#include "hefesto/shell/menu_bar_model.hpp"
#include "hefesto/shell/key_bindings_sheet.hpp"
#include "hefesto/shell/label_tool.hpp"
#include "hefesto/shell/panels_layout.hpp"
#include "hefesto/shell/window_focus.hpp"
#include "hefesto/shell/wiring_hud.hpp"
#include "hefesto/shell/pcell_dialog_model.hpp"
#include "hefesto/shell/script_consent_model.hpp"
#include "pcell_dialog.hpp"
#include "plot_export_dialog.hpp"
#include "sealring_dialog.hpp"
#include "signoff_panel.hpp"
#include "maze_helper_panel.hpp"
#include "mcp_screens.hpp"
#include "digital_screens.hpp"
#include "console_panel.hpp"
#include "hefesto/shell/console_session.hpp"
#include "hefesto/shell/mask_job_host.hpp"
#include "hefesto/shell/lvs_status.hpp"
#include "lvs_panel.hpp"
#include "runset_panel.hpp"
#include "waveform_panel.hpp"
#include "hefesto/shell/extract_button.hpp"
#include "hefesto/shell/file_picker_host.hpp"
#include "hefesto/shell/tcl_console.hpp"
#include "manager_panels.hpp"
#include "utility_windows.hpp"
#include "pdk_panel.hpp"
#include "ops_desktop_screens.hpp"
#include "raven_ui.hpp"
#include "screen_context.hpp"
#include "side_panels.hpp"
#include "view3d_view.hpp"
#include "schematic_view.hpp"

namespace hefesto::tech {
class Technology;
}

namespace hefesto::shell {

class MainWindow {
 public:
  /// `queue_mutex` is the lock shared with Raven around the Vulkan queue.
  /// `core` must outlive the window.
  MainWindow(ui::Runtime& runtime, const ShellOptions& options, std::mutex& queue_mutex, CoreSession& core);
  ~MainWindow();
  MainWindow(const MainWindow&) = delete;
  MainWindow& operator=(const MainWindow&) = delete;

  /// Shows rectangles that are not a cell (the benchmark's synthetic layout).
  void show_layout(const std::vector<render::LayeredRect>& rects);
  /// Runs one command line as typed in the command bar (Console echo, status).
  /// A line typed in the command bar: history-expanded, then run_line.
  void run_typed_line(const std::string& text);
  void run_line(const std::string& line);
  /// Runs `line` like run_line once the canvas has its size (the first
  /// frames), so view commands (`zoom`, `view`) act on the real viewport
  /// instead of being replaced by the initial fit (--run).
  void run_when_ready(std::string line) { pending_run_ = std::move(line); }
  /// Applies refreshes requested since the last frame (call once per frame,
  /// on the UI thread, outside any widget callback).
  void on_frame();

  [[nodiscard]] bool open() const { return window_.valid(); }
  [[nodiscard]] ui::FrameStats frame_stats() const { return window_.frame_stats(); }
  [[nodiscard]] std::size_t canvas_instances() const { return canvas_->instance_count(); }
  /// Saves the window --capture-window names (the main one by default).
  bool capture(const std::string& path) const;
  /// --capture-running: capture to `path` in the first frame a running
  /// script draws with its Interrupt card shown.
  void capture_when_card_shows(std::string path) { card_capture_ = std::move(path); }
  [[nodiscard]] bool card_captured() const noexcept { return card_captured_; }
  [[nodiscard]] bool card_capture_armed() const noexcept {
    return !card_capture_.empty() && capture_running_armed(pending_input_ ? &*pending_input_ : nullptr);
  }
  /// --input: steps or waits are left to play (a capture waits for them).
  [[nodiscard]] bool input_pending() const noexcept { return pending_input_ && !pending_input_->done(); }
  [[nodiscard]] std::string window_system() const { return window_.window_system(); }

  /// After the background DRC pump ran BackgroundHost::service() (UI
  /// thread, between commands): redraws the committed squares.
  void on_drc_service(std::size_t committed);

  /// M5 (task 12.2): the host of long GDS and CIF reads and writes, which
  /// pumps this window's frames and shows its Interrupt card.
  [[nodiscard]] MaskJobHost& mask_jobs() noexcept { return *mask_jobs_; }

  /// M4 Tcl console (m4_managers_window.cpp, SHELL-B): attaches the console
  /// and the manager procedures to the project's interpreter (startup's
  /// app::StartupEnvironment::configure_interpreter).
  void attach_interpreter(script::Interpreter& interp);

  /// M4 (m4_window.cpp): the desktop's script::ConsentHost asks through
  /// this window (board M4-Script-Consent). `host` must outlive the window.
  void set_consent_host(DesktopConsentHost* host);
  /// The consent prompt as a modal dialog; Escape answers Don't run. In a
  /// scripted capture the dialog is shown without waiting and the scripts
  /// are declined (nothing runs without an answer).
  script::ConsentDecision ask_consent(const ConsentPromptView& view);
  /// The theme's tokens, `icon` and fonts for a PromptDialog's M4 alert parts.
  [[nodiscard]] ui::DialogLook dialog_look(std::string_view icon) const;

  /// Benchmark hooks: realtime redraw, and a programmatic pan in pixels.
  void set_realtime(bool realtime) { canvas_->set_realtime(realtime); }
  void pan_pixels(double dx, double dy) { canvas_->pan_pixels(dx, dy); }

 private:
  void build_top_bar();
  struct TopButton {
    ui::Widget* widget = nullptr;  // owned by painted_
    float width = 0.0F;
  };
  TopButton add_top_button(ui::Box& row, std::string_view label, std::string_view icon, paint::ButtonStyle style,
                           std::string_view tooltip, std::function<void()> click);
  /// The top bar's Netlist button, driven by SchematicView::netlist_button_view.
  TopButton add_netlist_button(ui::Box& row);
  void refresh_netlist_button();
  /// M9 R9 (lvs_window.cpp, task 17.2): the LVS status chip (opens the
  /// result browser), the browser card, cross-probing and the Schematic
  /// tab's Run LVS.
  void build_lvs_chip(ui::Box& row);
  void build_lvs_browser();
  void show_lvs_browser(bool on);
  void refresh_lvs_browser();
  [[nodiscard]] std::vector<std::string> lvs_signoff_evidence();
  void probe_lvs_row(std::size_t row);
  void clear_lvs_probe();
  bool show_lvs_schematic(const netlist::SchematicRef& ref);
  TopButton add_lvs_run_button(ui::Box& row);
  [[nodiscard]] std::optional<std::string> schematic_lvs_command();
  /// M9 R10 (waveform_window.cpp, task 17.2): the Waveforms tab's viewer
  /// card, the Simulate button and its testbench panel, waveform
  /// cross-probing (trace to layout and schematic, probe to trace).
  void build_waveforms();
  void show_waveforms(bool on);
  void show_testbench_panel(bool on);
  void refresh_waveforms();
  void load_latest_job();
  void load_stored_job();
  void select_waveform_trace(std::size_t trace);
  void probe_waveform_net();
  void add_probed_vectors(const std::vector<std::string>& vectors);
  void clear_waveforms();
  TopButton add_simulate_button(ui::Box& row, std::string_view label);
  /// M9 R11 (VIEWS, waveform_window.cpp, task 17.2): the viewer hook of
  /// `sim view`, `sim cursor` and `sim probe -selection`, a running job's
  /// live points polled each frame, the run-set card, views.json, and the
  /// places of the LVS chip and the Simulate button for scripted captures.
  void teardown_waveforms();
  void poll_sim_jobs();
  void show_runset_panel(bool on);
  void sync_waveform_views();
  [[nodiscard]] diag::Outcome<std::vector<std::string>> probe_selection_vectors();
  void report_sim_controls() const;
  /// M7 (task 16.1, m7_window.cpp): the top bar's Extract button, driven by
  /// extract_button_view; a click runs `extract all` as a typed line.
  TopButton add_extract_button(ui::Box& row, std::string_view label);
  void refresh_extract_button();
  void report_extract_button() const;
  [[nodiscard]] ExtractButtonView extract_button() const;
  /// Hides top-bar groups that do not fit the window's width (on resize).
  void fit_top_bar();
  void build_center();
  void build_tool_rail(ui::Box& middle);
  void rail_click(std::string_view icon);
  [[nodiscard]] bool rail_tool_locked(std::string_view icon) const;
  void refresh_rail();
  void add_undo_buttons(ui::Box& row);
  /// cmd::PromptHost: a dialog (modal, or shown without waiting in a
  /// scripted capture, which then takes the default answer).
  std::size_t ask(std::string_view question, std::span<const std::string> answers, std::size_t default_answer);
  [[nodiscard]] std::optional<std::string> complete(const std::string& text);
  void show_prompt(const std::string& text);
  /// Places the panels as the layout has them (panels_host.cpp).
  void arrange_middle();
  /// Opens the shared popover menu at window point (x, y).
  void open_menu(const std::string& title, std::vector<MenuEntry> entries, float x, float y);
  /// The window point above the command bar where its popovers open.
  [[nodiscard]] std::pair<float, float> above_command_bar(std::size_t rows) const;
  void show_history();
  void show_undo_history(float x, float y);
  /// F6 / Shift-F6 and ^R in the command bar (the window's key hook).
  bool on_shortcut(int key, std::uint8_t modifiers);
  void cycle_focus(bool backward);
  void focus_view();
  void refresh_keys();
  void refresh_color_panel();
  /// The right dock shows the PDK manager, else the color window, else the Inspector.
  void update_right_dock();
  std::optional<std::string> set_paint_layer(std::optional<std::string> name);
  void clear_problems();
  void refresh_feedback();
  void build_command_bar();
  void build_status_bar();
  // M3 DRC (drc_window.cpp)
  void build_drc_chip(ui::Box& row);  // into top_groups_[1] (the chips)
  void open_drc_menu(float x, float y);
  [[nodiscard]] DrcStatusInput drc_status_input(const db::CellDef* root) const;
  [[nodiscard]] std::size_t count_root_errors(const db::CellDef* root) const;
  /// The inspector's "Design rules nearby" card for the window's root.
  [[nodiscard]] NearbyRulesView nearby_rules(const db::CellDef* root) const;
  /// `magic::drcmanager create`: shows and focuses (or hides) the DRC panel.
  void apply_drc_manager_request(const cmd::Invocation& invocation);
  /// The chip, status bar, Dock progress and DRC panel from the session.
  void refresh_drc();
  void refresh_drc_panel(const db::CellDef* root);
  /// Rebuilds the browser's list: DRCWhyAll (`drc listall why`) over the root.
  void rebuild_drc_list(const db::CellDef& root);
  void note_drc_command(const cmd::Invocation& invocation, const cmd::CommandResult& result);
  void show_why_popover();
  void post_drc_job_notice(double seconds);
  void register_view_commands();
  // M4 screens (m4_window.cpp; SHELL-A, openspec/changes/m4-scripting tasks 10.1-10.3)
  void build_m4();      // menu bar, script events, PCell dialog, declined banner
  void teardown_m4();   // first thing of the destructor
  void refresh_m4();    // after commands and between frames
  void refresh_menu_bar();
  void choose_menu_item(std::size_t menu, std::size_t entry);
  void drain_script_events();
  [[nodiscard]] bool scripts_declined() const;
  [[nodiscard]] PlaceDeviceView place_device_state(std::string_view filter = {}) const;
  void build_place_device();  // the popover: filter field over the device list
  void open_place_device();
  void filter_place_device(std::string_view filter);
  [[nodiscard]] bool place_filter_key(int key, std::uint8_t modifiers);
  void place_device_row(std::optional<std::size_t> row);
  void refresh_declined();
  void review_scripts();
  /// The PDK whose scripts the window's layout lacks (nullopt: none).
  [[nodiscard]] std::optional<script::PdkIdentity> declined_pdk() const;
  void reopen_declined_layout(const script::PdkIdentity& pdk, const platform::Path& script);
  /// Runs an M4 screen's Tcl script (gui_script.hpp) with the Console echo.
  cmd::CommandResult run_script_action(const std::string& script, cmd::Origin origin = cmd::Origin::gui);
  // M4 managers and Tcl console (m4_managers_window.cpp; SHELL-B, tasks 10.4-10.5)
  void build_m4b_console();  // in build_center: the Console tab's page
  void build_m4b();          // managers, utility windows, Interrupt card, FilePicker host
  void teardown_m4b();
  void refresh_m4b();        // between frames
  /// A frame pumped while a script runs: the scrim under its card, and the
  /// canvas and header brought up to date with the edits made so far.
  void show_script_progress();
  /// The frame a running script or mask job draws (input blocked).
  void pump_script_frame();
  bool m4b_shortcut(int key, std::uint8_t modifiers);
  /// A typed command-bar line runs in the project's interpreter through the
  /// console (one interpreter, one transcript); false without an interpreter.
  bool run_console_line(const std::string& line);
  void note_m4b_command(const cmd::Invocation& invocation, const cmd::CommandResult& result);
  void open_reorder();
  /// The left dock's tabs: Layers, Cells, Libraries.
  [[nodiscard]] ui::Widget& left_dock();
  // CARRY panel layout on screen (panels_host.cpp; m4-scripting task 11.2,
  // board M2-Panels): every panel in a frame with its header, docked left,
  // right or bottom, or floating over the canvas; collapsed docks as edge
  // strips; the layout restored at launch and saved on change and on quit.
  struct PanelFrame {
    std::string id;                 // the strip leader's `panel` word
    ui::Widget* content = nullptr;  // the panel's widget (not owned)
    std::optional<ui::Panel> card;  // holds `box` (a Panel has one child)
    ui::Box box = ui::Box::vertical();
    std::unique_ptr<ui::Painted> header;
  };
  enum class FrameState : std::uint8_t { hidden, header, expanded };
  void build_panels();  // in build_center: frames, strips, the restored layout
  void register_panel_command();
  [[nodiscard]] cmd::CommandResult panel_command(const std::vector<std::string>& args);
  void sync_panels_from_flags();
  void apply_panel_flags(const std::vector<std::string>& args);
  [[nodiscard]] FrameState frame_state(const std::string& id) const;
  [[nodiscard]] bool same_dock(std::string_view a, std::string_view b) const;
  [[nodiscard]] std::string frame_title(const std::string& id) const;
  [[nodiscard]] PanelFrame* frame(std::string_view id);
  void place_side(DockZone zone, int& index);
  void place_floating(PanelFrame& f);
  void header_click(const std::string& id, float x);
  void open_panel_menu(const std::string& id, float x, float y);
  void strip_click(std::size_t zone, float y);
  // Header drag to a dock (board M2-Panels tile 2): the header starts
  // Raven's drag, the docks, the canvas column and the strips take it.
  [[nodiscard]] std::optional<ui::Painted::DragData> begin_panel_drag(const std::string& id, float x, float y);
  bool panel_drop(ui::DropZone::Phase phase, float x, float y, std::string_view type);
  void end_panel_drag();
  void forget_ended_panel_drag();
  void bring_key_window_forward();
  void report_panel_rects() const;
  void build_drop_band();
  void paint_drop_band(ui::Painter& p) const;
  [[nodiscard]] DockGeometry dock_geometry() const;
  void fit_panels();  // per frame: the edge strips the window width needs
  [[nodiscard]] LayoutRect panel_window_rect() const;
  void save_panels();
  // CARRY tool states (label_tool_view.cpp; task 11.4, board M2-Tool-States).
  void build_label_popover();
  /// InputRouter's prompt: the Label sweep opens the popover, others fill the command bar.
  void route_prompt(const std::string& text);
  void open_label_popover(const db::Rect& box);
  void commit_label();
  void close_label_popover();
  void label_popover_closed();  // the popup closed (Escape, a click outside, Cancel, Add label)
  bool tool_shortcut(int key, std::uint8_t modifiers);  // Escape: the popover, `unmeasure`
  void note_tool_command(const cmd::Invocation& invocation);
  void refresh_tools();  // between frames
  [[nodiscard]] PaintToolState paint_state(const ToolButton& tool) const;
  // CARRY key-binding sheet (key_bindings_view.cpp; task 11.3, board M2-Key-Bindings).
  void build_key_sheet();
  void open_key_sheet();  // `panel keys show`
  void close_key_sheet();
  [[nodiscard]] bool keys_sheet_open() const { return key_card_.has_value() && keys_shown_; }
  void select_key_table(const std::string& table);
  void refresh_key_sheet();
  void edit_key_row(int row);
  void issue_key_commands(const std::vector<std::string>& lines);
  void load_key_file();
  bool key_sheet_shortcut(int key, std::uint8_t modifiers);
  // CARRY wiring feedback (wiring_hud_view.cpp; task 11.7, board M2-Wiring).
  void build_wiring_chip(ui::Box& row);  // in build_top_bar, after the DRC chip
  void build_wiring_views();             // the HUD over the canvas, the Wire inspector
  [[nodiscard]] bool wiring_tool_current() const;
  void refresh_wiring();  // between frames: chip, HUD, Wire inspector
  void refresh_wire_inspector();
  void on_command(const cmd::Invocation& invocation, const cmd::CommandResult& result);
  /// --pinch: injects the trackpad pinch and prints the zoom before and after.
  void poll_background();
  void run_pending_pinch();
  void run_pending_drag();
  void play_pending_input();
  void run_pending_press();
  /// The open M4 utility window --capture-window names; nullptr if closed.
  [[nodiscard]] const ui::Window* utility_window(std::string_view name) const;
  void on_problem(StatusKind kind, const std::string& panel_line, const std::string& status);
  void set_message(StatusKind kind, std::string text);
  /// Tells a screen reader of an error (assertive) or a warning (polite).
  static void announce(StatusKind kind, const std::string& status);
  [[nodiscard]] StatusBarText status_text();
  void update_status_accessibility();
  [[nodiscard]] std::size_t diagnostic_columns() const;
  void open_file();
  /// Opens files by content (File > Open, drag and drop; M6 D16): each
  /// runs as a typed `oasis read`, `gds read` or `load` line.
  void open_paths(const std::vector<std::string>& paths);
  void toggle_pdk_manager();
  void toggle_console();
  void apply_theme(ThemeMode mode);
  void sync_styles();
  void refresh_all();
  void refresh_header();
  /// The ▲ read-only chip after the cell name in the title block (M4).
  void paint_read_only_chip(ui::Painter& p, float x, float h, const ThemeTokens& t) const;
  static constexpr float kTitleChipGap = 8.0F;
  void refresh_status();
  void append_console(const std::string& command, const std::string& result);
  [[nodiscard]] ui::Panel& bar(const Rgba ThemeTokens::*token);

  ScreenContext ctx_;
  ShellOptions options_;
  ui::Window window_;
  WindowFocusStack focus_stack_{ui::kNoWidget};  // secondary windows and the key window (sign-off 2026-12-04)
  ui::Box root_ = ui::Box::vertical();
  std::vector<std::pair<ui::Panel, const Rgba ThemeTokens::*>> bars_;  // backgrounds re-tinted on theme change
  std::vector<std::unique_ptr<ui::Painted>> painted_;                   // every fixed painted widget
  std::unique_ptr<ui::Painted> status_bar_;
  std::string status_accessible_name_;  // last name given to status_bar_
  ui::Painted* console_toggle_ = nullptr;  // owned by painted_
  struct RailButton {
    ToolButton tool;
    ui::Painted* widget = nullptr;  // owned by painted_
  };
  std::vector<RailButton> rail_;
  ui::Painted* undo_button_ = nullptr;  // owned by painted_
  ui::Painted* redo_button_ = nullptr;  // owned by painted_
  UndoAffordance undo_state_;
  ui::Painted* clear_button_ = nullptr;  // owned by painted_
  ui::Painted* undo_off_chip_ = nullptr;  // owned by painted_: "▲ undo off" while recording is off
  ui::PopupMenu menu_;                    // the shared popover (one open at a time)
  std::vector<MenuEntry> menu_entries_;   // what menu_ shows
  FocusRegion focus_region_ = FocusRegion::canvas;
  ui::Box middle_ = ui::Box::horizontal();  // rail | docks and canvas
  ui::Box center_ = ui::Box::vertical();    // canvas over the bottom dock
  class DialogPromptHost;
  std::unique_ptr<cmd::PromptHost> prompt_host_;
  bool capture_mode_ = false;
  std::string card_capture_;  // --capture-running
  bool card_captured_ = false;  // --capture: dialogs do not wait
  bool layers_visible_ = true;
  bool inspector_visible_ = true;
  bool result_has_more_ = false;  // the last result had more lines than the status bar shows
  bool canvas_dirty_ = false;     // a `*bypass` command (motion): refresh the canvas and status only
  const db::CellDef* shown_root_ = nullptr;  // problem count resets with a new document (compared only)
  struct TopBarGroup {
    float width = 0.0F;
    std::vector<ui::Widget*> widgets;  // owned by painted_
  };
  std::vector<TopBarGroup> top_groups_;  // deferred actions, chips, view tabs (hidden in this order)
  float top_full_width_ = 0.0F;          // the top bar with every group shown
  float top_items_width_ = 0.0F;         // the always-shown buttons
  std::size_t top_item_count_ = 0;
  int top_fit_width_ = -1;               // the window width fit_top_bar last applied
  float undo_off_width_ = 0.0F;          // the "undo off" chip, counted while shown

  std::unique_ptr<LayoutCanvas> canvas_;
  // M10 (task 9.1): the 3D view, shown instead of the canvas while the
  // editor-view tab "3D" is active (view3d_view.hpp).
  std::unique_ptr<View3dView> view3d_;
  bool view3d_tab_ = false;
  ui::Painted* view_tabs_widget_ = nullptr;  // the segmented editor-view tabs (owned by painted_)
  ui::Painted* netlist_button_ = nullptr;    // the top bar's Netlist (owned by painted_)
  ui::Painted* extract_button_ = nullptr;    // M7: the top bar's Extract (owned by painted_)
  void show_view3d_tab(bool on);
  /// A click at `x` on the editor-view tabs: Layout shows the canvas, 3D shows the 3D view or runs render3d.
  void click_view_tab(float x, const std::vector<std::string_view>& tabs, std::size_t tab_3d);
  std::unique_ptr<LeftPanel> left_;
  std::unique_ptr<InspectorPanel> inspector_;
  std::unique_ptr<PdkPanel> pdk_;
  // M8 (task 13.2): the Schematic tab's view, shown instead of the canvas
  // while the editor-view tab "Schematic" is active (schematic_view.hpp).
  std::unique_ptr<SchematicView> schematic_view_;
  bool schematic_tab_ = false;
  void show_schematic_tab(bool on);
  // M8 round 7: `tab ?layout|schematic|3d?` shows an editor view without its
  // segment (the view tabs give way in a narrow top bar).
  void register_tab_command();
  [[nodiscard]] cmd::CommandResult tab_command(const std::vector<std::string>& args);
  bool pdk_visible_ = false;
  std::unique_ptr<ColorPanel> color_;
  bool color_visible_ = false;  // a color window is open
  ui::Tabs console_tabs_ = ui::Tabs::create();
  ui::ListPanel console_ = ui::ListPanel::create();  // command echo and full results
  ui::ListPanel diagnostics_ = ui::ListPanel::create();
  ui::ListPanel feedback_ = ui::ListPanel::create();
  ui::ListPanel keys_ = ui::ListPanel::create();  // the key-binding sheet (Keys tab)
  std::vector<std::string> key_edits_;            // per Keys row: its `macro …` line (empty: a heading)
  std::size_t keys_signature_ = 0;                // bindings shown (rebuilt when it changes)
  bool keys_shown_ = false;                       // `panel keys show`
  std::vector<FeedbackRow> feedback_rows_;
  bool console_visible_ = false;
  // Diagnostics panel lines, problem counts and status messages.
  ProblemSink problems_{[this](StatusKind kind, const std::string& line, const std::string& status) {
    on_problem(kind, line, status);
  }};
  std::unique_ptr<ui::CommandBar> command_bar_;

  // M3 DRC.
  std::unique_ptr<DrcLink> drc_link_;
  std::unique_ptr<DrcPanel> drc_panel_;
  ui::Painted* drc_chip_ = nullptr;  // owned by painted_
  ui::Toast toast_ = ui::Toast::create();
  DrcStatusView drc_view_;
  bool drc_visible_ = false;
  bool drc_progress_ = false;           // the Dock shows the indeterminate progress
  std::size_t drc_errors_ = 0;          // the root's error tiles (read while idle)
  std::uint64_t drc_serial_ = ~std::uint64_t{0};  // DrcLink::serial() last applied
  std::optional<DrcFindReport> last_find_;  // the last `drc find` of the shown root
  const db::CellDef* find_root_ = nullptr;  // the root last_find_ belongs to (compared only)
  std::optional<db::Rect> find_box_;        // where last_find_ left the box (the canvas tag shows while it stays)
  std::optional<DrcWhyPopover> pending_why_;  // a `drc why` to show at the box
  bool why_open_ = false;
  bool rebuild_requested_ = false;      // a `drc catchup` ran: rebuild the list even with DRC off
  bool drc_rows_changed_ = true;
  const db::CellDef* list_root_ = nullptr;  // compared, never dereferenced
  DrcLink::Stamp list_stamp_;

  // M4 screens (SHELL-A).
  std::unique_ptr<ui::MenuBar> menu_bar_;
  MenuBarView menu_view_;
  std::size_t menu_signature_ = 0;
  bool menu_built_ = false;
  bool menu_native_ = false;  // the system shows the bar (macOS)
  ScriptEventCollector script_events_;
  std::unique_ptr<PCellDialogWindow> pcell_dialog_;
  // m13-operations 15.1-15.3: first-launch sheet, Privacy & Updates, New Project wizard.
  std::unique_ptr<operations::OpsDesktopScreens> ops_screens_;
  // The Place device popover (a Raven popup, ui::Popup): title, filter, list.
  std::optional<ui::Panel> place_card_;
  std::optional<ui::Panel> place_inner_;
  ui::Box place_box_ = ui::Box::vertical();
  std::optional<ui::Label> place_title_;
  std::unique_ptr<ui::TextInput> place_filter_;
  std::unique_ptr<ui::Table> place_list_;
  std::unique_ptr<ui::Popup> place_popup_;
  std::vector<PlaceDeviceEntry> place_entries_;  // the list's rows (filtered)
  std::optional<std::size_t> place_row_;         // the highlighted row (Return places it)
  std::string recent_device_;  // the last Place device script (listed last)
  DesktopConsentHost* consent_host_ = nullptr;
  ui::Box declined_bar_ = ui::Box::horizontal();  // banner over the canvas while scripts are declined
  std::optional<ui::Label> declined_text_;
  std::unique_ptr<ui::Button> review_button_;
  std::string declined_banner_;  // the banner text shown (empty: hidden)

  // M4 managers and Tcl console (SHELL-B).
  std::unique_ptr<TclConsoleSession> console_session_;
  std::unique_ptr<MaskJobHost> mask_jobs_;
  std::unique_ptr<LvsShellLink> lvs_link_;  // M9 LVSFLOW: runs, replace flow, stale hook, chip
  std::unique_ptr<LvsPanel> lvs_panel_;     // M9 R9: the result browser card over the canvas
  bool lvs_visible_ = false;
  bool lvs_result_changed_ = false;  // a run ended since the browser's rows were built
  std::string lvs_shown_;            // the document the browser's rows show
  // M9 R10 (waveform_window.cpp): the waveform viewer, its card, the
  // testbench panel and the cross-probe highlight (client `sim-probe`).
  std::unique_ptr<WaveformViewer> waveform_viewer_;
  std::unique_ptr<WaveformPanel> waveform_panel_;
  std::unique_ptr<TestbenchPanel> testbench_panel_;
  std::unique_ptr<LvsLayoutHighlight> sim_highlight_;
  ui::Painted* simulate_button_ = nullptr;
  bool waveforms_visible_ = false;
  bool testbench_visible_ = false;
  std::string waveform_job_;     // the job whose traces the viewer shows
  std::string waveform_notice_;  // the card's line under the title
  std::vector<sim::Vector> waveform_stored_;  // the vectors of a stored job shown (no manager record)
  // M9 R11 (VIEWS, waveform_window.cpp): live points, the run-set card,
  // the testbench whose views.json the viewer shows, and stored jobs read
  // by `sim view trace add`.
  LiveTraces waveform_live_;
  bool waveform_subscribed_ = false;
  std::unique_ptr<RunSetPanel> runset_panel_;
  bool runset_visible_ = false;
  ui::Painted* lvs_chip_ = nullptr;  // the top bar's LVS chip (lvs_window.cpp)
  std::string waveform_testbench_;
  std::string waveform_saved_;  // the views.json text last written or read
  std::shared_ptr<std::map<std::string, std::vector<sim::Vector>>> waveform_cache_ =
      std::make_shared<std::map<std::string, std::vector<sim::Vector>>>();
  std::unique_ptr<TclConsole> tcl_console_;
  std::unique_ptr<ConsolePanel> console_panel_;
  std::unique_ptr<ManagerPanels> managers_;
  std::unique_ptr<TextHelperWindow> text_helper_;
  std::unique_ptr<ReorderWindow> reorder_;
  std::unique_ptr<DesktopFilePicker> file_picker_;
  ui::Tabs left_tabs_ = ui::Tabs::create();  // Layers | Cells | Libraries
  bool tech_shown_ = false;          // the technology manager in the right dock (`techmanager create`)

  // CARRY panel layout (panels_host.cpp).
  PanelLayout panels_ = default_panel_layout();  // the saved layout (collapsed states mirror the flags)
  std::vector<std::unique_ptr<PanelFrame>> frames_;
  std::array<std::unique_ptr<ui::Painted>, 3> strips_;      // left, right, bottom edge strips
  std::array<std::vector<std::string>, 3> strip_panels_;    // what each strip lists
  ui::Box right_stack_ = ui::Box::vertical();  // Inspector, PDK manager, color window, DRC error area (one shown)
  std::array<ui::Box, 2> side_docks_{ui::Box::vertical(), ui::Box::vertical()};  // left, right: frames stacked
  std::optional<PanelDrag> panel_drag_;                 // the header drag in progress
  ui::Overlay window_root_ = ui::Overlay::create();     // root_ under the drop band
  std::unique_ptr<ui::Painted> drop_band_;              // the dashed ember drop zone of a header drag
  std::vector<std::unique_ptr<ui::DropZone>> drop_zones_;  // where a header drag can end
  int panels_fit_width_ = -1;                  // the window width fit_panels last applied
  bool narrow_left_ = false;                   // fit_to_window turned the left dock into its strip
  bool narrow_right_ = false;

  // CARRY tool states (label_tool_view.cpp).
  LabelPopover label_popover_;
  MeasureEscape measure_escape_;
  bool measure_armed_ = false;  // a Measure sweep's `measure` ran: arm measure_escape_ after its line
  std::optional<ui::Panel> label_card_;  // the popover's content (label_popup_)
  std::optional<ui::Panel> label_inner_;
  ui::Box label_box_ = ui::Box::vertical();
  std::optional<ui::Label> label_title_;
  std::unique_ptr<ui::TextInput> label_text_;
  std::unique_ptr<ui::ComboBox> label_position_;
  std::unique_ptr<ui::TextInput> label_layer_;
  std::unique_ptr<ui::Button> label_cancel_;
  std::unique_ptr<ui::Button> label_ok_;
  std::unique_ptr<ui::Popup> label_popup_;  // the card as a Raven popup at the box

  // CARRY key-binding sheet (key_bindings_view.cpp).
  std::optional<KeyBindingSheet> key_sheet_;
  std::optional<ui::Panel> key_card_;
  bool key_card_hosted_ = false;  // M8 round 9: over the whole window (window_root_), added on first open
  std::optional<ui::Panel> key_inner_;
  ui::Box key_box_ = ui::Box::vertical();
  ui::Box key_table_host_ = ui::Box::horizontal();
  std::optional<ui::Label> key_title_;
  std::unique_ptr<ui::ComboBox> key_table_choice_;
  std::vector<std::unique_ptr<ui::ComboBox>> key_old_choices_;  // hidden choosers of earlier table lists
  std::vector<std::string> key_tables_;                         // the chooser's tables, in order
  std::vector<std::string> key_table_labels_;
  std::unique_ptr<ui::Table> key_list_;
  std::vector<std::pair<::hefesto::ui::Key, ::hefesto::ui::Macro>> key_rows_;
  std::vector<std::unique_ptr<ui::Button>> key_buttons_;
  std::optional<ui::Label> key_capture_;
  std::unique_ptr<ui::TextInput> key_command_;
  std::unique_ptr<ui::Button> key_save_;
  std::unique_ptr<ui::Button> key_cancel_;
  std::optional<ui::Label> key_warning_;
  std::unique_ptr<ui::Button> key_replace_;

  // CARRY wiring feedback (wiring_hud_view.cpp).
  ui::Painted* wiring_chip_ = nullptr;  // owned by painted_
  std::string wiring_chip_text_;
  std::unique_ptr<ui::Painted> wiring_hud_;
  std::string wiring_hud_line_;
  ui::Box wire_box_ = ui::Box::vertical();  // the Wire inspector, in right_stack_
  bool wire_box_shown_ = false;
  std::optional<ui::Label> wire_section_;
  std::optional<ui::Label> wire_type_;
  std::optional<ui::Label> wire_width_;
  std::optional<ui::Label> wire_stack_label_;
  std::vector<std::unique_ptr<ui::Button>> wire_buttons_;
  ui::ListPanel wire_stack_ = ui::ListPanel::create();
  WireInspectorView wire_view_;
  const tech::Technology* wiring_tech_ = nullptr;  // compared only
  wiring::WiringSection wiring_section_;
  bool select_tag_pending_ = false;  // a `select` just ran: its tag refreshes, never opens, the text helper

  CoreCommandSink core_sink_;
  CommandBarModel command_model_{core_sink_};
  HeaderText header_;
  /// The window's layout is read-only (its root cell is: locked, not
  /// writeable, or declined PDK scripts; board M4-Script-Consent tile 6):
  /// the ▲ read-only chip and the editing tools off.
  bool layout_read_only_ = false;
  std::string message_;  // status-bar message, always "<shape> <text>"
  StatusKind message_kind_ = StatusKind::info;
  std::string pending_run_;          // run_when_ready
  std::optional<PinchOption> pending_pinch_;  // --pinch, after pending_run_
  std::optional<DragOption> pending_drag_;    // --drag, after pending_run_
  std::optional<InputPlayer> pending_input_;  // --input, after pending_drag_
  int input_settle_frames_ = 10;              // frames before the first --input step
  std::optional<DragOption> pending_press_;   // --press, after pending_drag_
  bool menu_in_window_ = false;               // --menu-bar-in-window
  int menu_quiet_frames_ = 0;  // frames since the menu bar was last rebuilt (a rebuild closes an open menu)
  std::string capture_window_ = "main";       // --capture-window
  UndoMark undo_mark_;                        // the undo log after the last command
  std::optional<std::string> undo_message_;  // "Undid … · N more steps", not shown yet
  bool in_command_ = false;          // run_line is executing a command line
  std::string command_problem_;      // first warning raised by that command line
  StatusKind command_problem_kind_ = StatusKind::warning;
  bool reveal_diagnostics_ = false;  // an error outside the command bar: open the Diagnostics tab
  const tech::Technology* styled_tech_ = nullptr;  // technology whose display styles are loaded
  bool dirty_ = true;

  // M11 MCP server (openspec/changes/m11-agent-mcp-server tasks 17.2-17.4, SHELL;
  // mcp_window.cpp): the desktop endpoint, its screens over the canvas and in
  // their windows, the command loop's drain of agent calls and the status chip.
  void build_mcp();
  void teardown_mcp();
  void drain_mcp();
  [[nodiscard]] std::optional<StatusChip> mcp_chip() const;
  std::shared_ptr<std::atomic<bool>> mcp_alive_;  // read by the waker's posted tasks
  std::unique_ptr<mcp::McpWindowWiring> mcp_wiring_;
  std::unique_ptr<mcp::McpScreens> mcp_screens_;

  // M10 plot/route (openspec/changes/m10-plot-route tasks 13.2, 13.3, SHELL):
  // File > Export Image… (plot_export_window.cpp) and Options > Maze Router
  // (maze_helper_window.cpp); built in build_m4, synced in refresh_m4.
  void build_m10_plot_route();
  void refresh_m10_plot_route();
  void teardown_m10_plot_route();
  /// The M10 menu items; true when `item` was one (and was handled).
  bool choose_m10_plot_route_item(const MenuBarItem& item);
  void set_maze_router_option(bool open);
  std::unique_ptr<PlotExportDialog> plot_export_;
  std::unique_ptr<MazeHelperPanel> maze_helper_;

  // M10 digital flow (openspec/changes/m10-digital-flow tasks 7.2, 7.3, SHELL):
  // the Digital menu's block screens (digital_window.cpp).
  void build_m10_digital();
  void refresh_m10_digital();
  void teardown_m10_digital();
  bool choose_m10_digital_item(const MenuBarItem& item);
  std::unique_ptr<digital::DigitalScreens> digital_screens_;

  // M13 seal ring (openspec/changes/m13-tapeout-sealring task 11.2, SHELL):
  // Tapeout > Seal Ring… (sealring_dialog.hpp); built in build_m4, synced in refresh_m4.
  std::unique_ptr<SealRingDialog> sealring_dialog_;

  // M13 sign-off (openspec/changes/m13-tapeout-signoff task 16.2, SHELL; Q-TAPEOUT-324, -326): the
  // Sign-off panel that Window > Sign-off and `signoff panel` open; built in build_m4, synced in refresh_m4.
  std::unique_ptr<signoff::SignoffPanel> signoff_panel_;
};

}  // namespace hefesto::shell
