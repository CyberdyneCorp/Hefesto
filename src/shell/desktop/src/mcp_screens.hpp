// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Raven screens of the M11 MCP server (board docs/design/mockups/
// AgentMCP.dc.html; openspec/changes/m11-agent-mcp-server tasks 17.2-17.4,
// round 3; design D19; Q-AGENT-19, -20, -31, -65, -67, -68), over the
// toolkit-free view models and the main window's wiring
// (mcp_window_wiring.hpp):
//   - the MCP Server sheet (pins 2-4) over McpSheetModel: Enable, Read
//     (always), Edit, Run, Approve without asking, Scratch mode, the
//     confidential acknowledgment, the readable-data note, the attach line
//     with Copy, the clients with Disconnect (and Review for a scratch
//     client), Apply;
//   - the approval card (pin 5) over McpApprovalModel: a non-modal card
//     above the canvas, "<client> wants to <tool>", class, summary, the
//     countdown, "+n waiting", Allow once / Allow for this connection /
//     Deny. It is refreshed in every frame, including the frames the
//     desktop approver pumps while the call waits;
//   - the canvas highlight (pin 11): McpHighlight::pixels stroked over the
//     layout (ember outline, the canvas's dark tokens) for 2 s;
//   - the MCP Activity panel (pins 7-9) over McpActivityModel and
//     load_activity: search, class filter, Problems only, the list, one
//     call's detail with Show region, the footer, Export range;
//   - the scratch review (pin 10) over McpScratchModel: the changed cells
//     with Include, the selected cell's two bounding boxes, Apply, Discard.
// Gaps from the board (utility windows instead of the sheet and the docked
// panel; the side-by-side view as titles and boxes, not two canvases) are
// recorded in docs/design/m11-mcp-ui-conformance.md.
//
// Desktop only. Raven-free: built from the raven_ui wrappers. Owner: SHELL.

#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/render/camera.hpp"
#include "hefesto/shell/mcp_activity_model.hpp"
#include "hefesto/shell/mcp_scratch_model.hpp"
#include "hefesto/shell/mcp_sheet_model.hpp"
#include "hefesto/shell/mcp_window_wiring.hpp"
#include "ops_window_support.hpp"
#include "raven_ui.hpp"
#include "screen_context.hpp"

namespace hefesto::shell::mcp {

/// The canvas camera of a painted overlay `w` x `h` (logical pixels), and
/// the window's pixel ratio; nullopt without a layout window.
struct CanvasView {
  render::Camera camera;
  double pixel_ratio = 1.0;
};
using CanvasViewSource = std::function<std::optional<CanvasView>(float w, float h)>;

class McpScreens {
 public:
  McpScreens(ScreenContext& ctx, McpWindowWiring& wiring, CanvasViewSource canvas);
  ~McpScreens();
  McpScreens(const McpScreens&) = delete;
  McpScreens& operator=(const McpScreens&) = delete;

  /// The approval card and the highlight, added over the canvas by the window.
  [[nodiscard]] ui::Widget& card_widget() noexcept { return card_; }
  [[nodiscard]] ui::Widget& highlight_widget() noexcept { return *highlight_; }

  /// "MCP Server…": opens (or raises) the sheet on the saved opt-in.
  void open_sheet();
  /// "MCP Activity": shows the panel (reading the audit files) or hides it.
  void toggle_activity();

  /// What one frame's sync() found.
  struct Synced {
    bool animate = false;         // the card or the highlight needs another frame
    bool status_changed = false;  // the endpoint changed: the status chip is redrawn
  };
  /// Once per frame: the card, the highlight, the windows.
  Synced sync();
  /// The card alone (each frame the approver pumps while a call waits).
  void sync_card();

 private:
  // approval card
  void build_card();
  void choose(ApprovalChoice choice);
  // MCP Server sheet
  void build_sheet();
  void add_sheet_rows(ui::Box& column);
  void add_sheet_footer(ui::Box& column);
  void refresh_sheet();
  void refresh_sheet_rows(const McpSheetView& v);
  void apply_sheet();
  // MCP Activity panel
  void build_activity();
  void add_activity_filters(ui::Box& column);
  void add_activity_export(ui::Box& column);
  void reload_activity();
  void refresh_activity();
  void refresh_detail();
  void show_region();
  void export_range();
  // scratch review
  void open_scratch(std::size_t client_row);
  void build_scratch();
  void refresh_scratch();

  ScreenContext& ctx_;
  McpWindowWiring& wiring_;
  CanvasViewSource canvas_;
  std::uint64_t seen_generation_ = 0;

  ui::Panel card_;
  ui::Box card_column_ = ui::Box::vertical();
  std::optional<ui::Label> card_title_;
  std::optional<ui::Label> card_meta_;
  std::optional<ui::Label> card_summary_;
  std::vector<std::unique_ptr<ui::Button>> card_buttons_;
  bool card_shown_ = false;

  std::unique_ptr<ui::Painted> highlight_;
  bool highlight_shown_ = false;

  McpSheetModel sheet_;
  operations::OpsWindow sheet_window_;
  std::vector<std::unique_ptr<ui::CheckBox>> sheet_checks_;  // SheetToggle order
  std::optional<ui::Label> sheet_state_;
  std::optional<ui::Label> sheet_notes_;
  std::optional<ui::Label> sheet_attach_;
  std::optional<ui::Label> sheet_error_;
  std::unique_ptr<ui::Table> sheet_clients_;
  std::vector<std::unique_ptr<ui::Button>> sheet_buttons_;
  std::unique_ptr<ui::Button> sheet_apply_;
  std::vector<SheetClientRow> client_rows_;
  int client_selected_ = -1;

  McpActivityModel activity_;
  operations::OpsWindow activity_window_;
  std::unique_ptr<ui::TextInput> activity_search_;
  std::unique_ptr<ui::ComboBox> activity_class_;
  std::unique_ptr<ui::CheckBox> activity_problems_;
  std::unique_ptr<ui::Table> activity_table_;
  std::optional<ui::Label> activity_detail_;
  std::optional<ui::Label> activity_footer_;
  std::unique_ptr<ui::TextInput> export_from_;
  std::unique_ptr<ui::TextInput> export_to_;
  std::vector<std::unique_ptr<ui::Button>> activity_buttons_;
  int class_index_ = 0;          // the class filter's entry (the combo box has no getter)
  bool problems_only_ = false;
  std::vector<ActivityRow> activity_rows_;
  std::optional<std::size_t> activity_record_;

  std::unique_ptr<McpScratchPort> scratch_port_;
  std::unique_ptr<McpScratchModel> scratch_;
  operations::OpsWindow scratch_window_;
  std::unique_ptr<ui::Table> scratch_table_;
  std::optional<ui::Label> scratch_side_;
  std::optional<ui::Label> scratch_message_;
  std::unique_ptr<ui::Button> scratch_apply_;
  std::vector<std::unique_ptr<ui::Button>> scratch_buttons_;
};

}  // namespace hefesto::shell::mcp
