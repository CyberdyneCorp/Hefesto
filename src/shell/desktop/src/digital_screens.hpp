// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Digital menu's block screens (board docs/design/mockups/
// DigitalBlocks.dc.html; openspec/changes/m10-digital-flow tasks 4.8
// desktop part, 7.2, 7.3; design D13, D14): the Blocks window (the Blocks
// list with the Block Inspector beside it), the Import Block sheet, the
// Place Block dialog and the Supply panel, each a utility window over its
// toolkit-free view model (digital_*_model.hpp) and the core adapter
// (digital_core_service.hpp). Gaps from the board (utility windows instead
// of the docked side panel and sheets) are recorded in
// docs/design/m10-digital-flow-ui-conformance.md.
//
// Project open: on the first frame the screens index `<project>/blocks`
// (the working directory, the desktop's project folder) and run the
// attachment hash check on the DigitalJobHost off the UI thread; the
// DIGITAL-BLOCK-009 mismatches reach the console, the panel's warning
// count and the inspector. Import planning is a job of the same host
// (progress, Cancel); commits, representation switches, placements and
// supply edits run on the UI thread through `run` (echoed, logged, one undo
// group each).
//
// Round 3 adds the inspector's Reveal file and Open DEF view buttons, the
// Supply panel's Copy PDN entries and canvas picks (Use selection, Use box
// centre), and owns the flow and results windows (digital_flow_screens.hpp).
//
// Desktop only. Raven-free: built from the raven_ui wrappers. Owner: SHELL.

#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "hefesto/shell/digital_block_inspector_model.hpp"
#include "hefesto/shell/digital_blocks_model.hpp"
#include "hefesto/shell/digital_core_service.hpp"
#include "hefesto/shell/digital_import_model.hpp"
#include "hefesto/shell/digital_job_host.hpp"
#include "hefesto/shell/digital_place_model.hpp"
#include "hefesto/shell/digital_supply_model.hpp"
#include "digital_flow_screens.hpp"
#include "raven_ui.hpp"
#include "screen_context.hpp"

namespace hefesto::shell::digital {

class DigitalScreens {
 public:
  using Run = std::function<cmd::CommandResult(const std::string& line)>;
  /// A console line: stdout, or ▲ stderr when `error`.
  using Print = std::function<void(const std::string& text, bool error)>;

  DigitalScreens(ScreenContext& ctx, Run run, Print print);
  ~DigitalScreens();
  DigitalScreens(const DigitalScreens&) = delete;
  DigitalScreens& operator=(const DigitalScreens&) = delete;

  /// A Digital menu window action (digital_menu.hpp); false for other scripts.
  bool choose(std::string_view script);
  /// Flow Designs: selects a design by name (DigitalFlowScreens::select_design).
  std::optional<std::string> select_flow_design(const std::string& name) { return flow_.select_design(name); }
  /// Once per frame: project open, the job host's poll, window closes.
  void sync();
  /// A job or a watched run is going (the main window keeps frames coming).
  [[nodiscard]] bool busy() const { return jobs_.busy() || flow_.busy(); }

 private:
  struct Win;  // one utility window with its widgets

  void open_project();
  void hash_check_ended(bool cancelled);
  // Blocks window and inspector
  void open_blocks();
  void build_blocks();
  void refresh_blocks();
  void refresh_inspector();
  void build_inspector_buttons(ui::Box& column);
  void reveal_view_file();
  // Import Block sheet
  void open_import();
  void build_import();
  void build_import_source(ui::Box& column);
  void build_import_views(ui::Box& column);
  void build_import_footer(ui::Box& column);
  void refresh_import();
  void commit_import();
  // Place Block dialog
  void open_place();
  void build_place();
  void refresh_place();
  // Supply panel
  void open_supply();
  void build_supply();
  void refresh_supply();
  void rebuild_supply_pickers();
  void build_supply_picks(ui::Box& footer);

  void report(const ServiceResult& result);
  void close_requested();

  ScreenContext& ctx_;
  Run run_;
  Print print_;
  CoreDigitalBlockService service_;
  DigitalJobHost jobs_;
  DigitalBlocksModel blocks_model_;
  DigitalBlockInspectorModel inspector_model_;
  DigitalImportModel import_model_;
  DigitalPlaceModel place_model_;
  DigitalSupplyModel supply_model_;
  bool project_opened_ = false;
  std::shared_ptr<std::vector<HashMismatch>> hash_result_;

  std::unique_ptr<Win> blocks_;
  std::unique_ptr<Win> import_;
  std::unique_ptr<Win> place_;
  std::unique_ptr<Win> supply_;
  std::optional<std::size_t> supply_row_;   // the Supply table's selected row
  std::optional<std::size_t> import_row_;   // the Import table's selected row
  std::optional<std::size_t> view_row_;     // the inspector's Views table selected row
  DigitalFlowScreens flow_;                 // round 3: the flow and results windows
};

}  // namespace hefesto::shell::digital
