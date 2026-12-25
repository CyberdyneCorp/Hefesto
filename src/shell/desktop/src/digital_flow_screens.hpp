// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Digital menu's flow and results screens (boards docs/design/mockups/
// DigitalFlowRun.dc.html and DigitalResults.dc.html; openspec/changes/
// m10-digital-flow tasks 10.4, 13.3, 13.4; design D13, D14): utility
// windows over the toolkit-free view models and the core adapters.
//
//   Flow Designs    the design list (the project folder and its
//                   sub-folders), New design, and the configuration editor
//                   beside it (key table, value field, Save)
//   Installations   the registered installations, Check version on a job host
//   Run             the launch sheet (installation, PDK, library, steps,
//                   jobs, the argument vector), then the untested-version
//                   warning and the consent dialog in the same window; Run
//                   starts the flow on a job host (start() re-queries the
//                   version) and opens the progress view
//   Progress        step line, fraction or indeterminate, log tail, counts,
//                   live metrics, Cancel with the escalation line, the
//                   close-with-active-run dialog (Q-DIGITAL-91); a design's
//                   live run is re-attached when the design is opened
//   Runs            run list and the tabs Summary, Metrics, Logs, Violations
//                   (zoom through the canvas: the `box values …; findbox
//                   zoom` line runs through the window's script action) and
//                   Compare (layout comparison disabled, Q-DIGITAL-29)
//   Export Macro    cell, folder, LEF mode, SPICE file, supply nets, Check,
//                   Export (`block export …` through the script action)
//
// Loads, version queries, starts and report reads run on DigitalJobHosts;
// the watcher polls the run on its own worker. Gaps from the boards are in
// docs/design/m10-digital-flow-ui-conformance.md. Desktop only. Raven-free:
// built from the raven_ui wrappers. Owner: SHELL.

#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "hefesto/shell/digital_export_core_service.hpp"
#include "hefesto/shell/digital_export_model.hpp"
#include "hefesto/shell/digital_flow_config_model.hpp"
#include "hefesto/shell/digital_flow_core_service.hpp"
#include "hefesto/shell/digital_flow_launch_model.hpp"
#include "hefesto/shell/digital_flow_progress_model.hpp"
#include "hefesto/shell/digital_flow_run_service.hpp"
#include "hefesto/shell/digital_job_host.hpp"
#include "hefesto/shell/digital_run_detail_model.hpp"
#include "hefesto/shell/digital_runs_model.hpp"
#include "raven_ui.hpp"
#include "screen_context.hpp"

namespace hefesto::shell::digital {

class DigitalFlowScreens {
 public:
  using Run = std::function<cmd::CommandResult(const std::string& line)>;
  using Print = std::function<void(const std::string& text, bool error)>;

  DigitalFlowScreens(ScreenContext& ctx, Run run, Print print);
  ~DigitalFlowScreens();
  DigitalFlowScreens(const DigitalFlowScreens&) = delete;
  DigitalFlowScreens& operator=(const DigitalFlowScreens&) = delete;

  /// A flow or results window action (digital_menu.hpp); false for other scripts.
  bool choose(std::string_view script);
  /// Selects the flow design `name` in Flow Designs (opened if needed) as a
  /// click on its row does: a live run of the design is re-attached and its
  /// progress view opens (Q-DIGITAL-23). nullopt when no design has that
  /// name; else the re-attached run's tag, "" when none was re-attached.
  std::optional<std::string> select_design(const std::string& name);
  /// Once per frame: the job hosts, the watcher, window closes.
  void sync();
  /// A job or a watched run is going: the main window keeps frames coming.
  [[nodiscard]] bool busy() const;

 public:
  struct Win;  // one utility window (defined in the .cpp)

 private:

  // Flow Designs and the configuration editor
  void open_designs();
  void build_designs();
  void build_design_list(Win& w, ui::Box& column);
  void build_config_editor(Win& w, ui::Box& column);
  void refresh_designs();
  void refresh_config();
  void design_chosen(int row);
  void config_key_chosen(int row);
  // Installations
  void open_installations();
  void build_installations();
  void refresh_installations();
  // Run (launch sheet, warning, consent)
  void open_launch();
  void build_launch();
  void build_launch_answers(Win& w, ui::Box& column);
  void rebuild_launch_pickers();
  void refresh_launch();
  void launch_ended();
  // Progress
  void open_progress();
  void build_progress();
  void refresh_progress();
  void progress_close_requested();
  // Runs window
  void open_runs(int tab);
  void build_runs();
  ui::Box build_summary_tab(Win& w);
  ui::Box build_logs_tab(Win& w);
  ui::Box build_violations_tab(Win& w);
  ui::Box build_compare_tab(Win& w);
  void refresh_runs();
  void refresh_summary();
  void refresh_logs();
  void refresh_violations();
  void refresh_compare();
  void run_chosen(int row);
  void zoom_to_selected();
  // Export Macro
  void open_export();
  void build_export();
  void refresh_export();

  void close_requested();
  void poll_jobs();
  void report(const ServiceResult& result);
  [[nodiscard]] std::optional<std::string> selected_design_dir() const;

  ScreenContext& ctx_;
  Run run_;
  Print print_;
  CoreFlowConfigService config_service_;
  CoreFlowRunService run_service_;
  CoreFlowResultsService results_service_;
  CoreMacroExportService export_service_;
  DigitalJobHost install_jobs_;
  DigitalJobHost launch_jobs_;
  DigitalJobHost runs_jobs_;
  DigitalJobHost log_jobs_;
  DigitalJobHost violation_jobs_;
  DigitalJobHost compare_jobs_;
  DigitalFlowWatcher watcher_;
  DigitalFlowDesignsModel designs_model_;
  DigitalFlowConfigModel config_model_;
  DigitalFlowInstallationsModel installations_model_;
  DigitalFlowLaunchModel launch_model_;
  DigitalFlowProgressModel progress_model_;
  DigitalRunsModel runs_model_;
  DigitalRunLogModel log_model_;
  DigitalViolationsModel violations_model_;
  DigitalCompareModel compare_model_;
  DigitalExportModel export_model_;

  std::unique_ptr<Win> designs_;
  std::unique_ptr<Win> installations_;
  std::unique_ptr<Win> launch_;
  std::unique_ptr<Win> progress_;
  std::unique_ptr<Win> runs_;
  std::unique_ptr<Win> export_;
  std::optional<std::size_t> config_row_;
  std::optional<RunHandle> runs_run_;   // the Runs window's selected run
  bool runs_loading_ = false;           // the runs model's load, last frame
  bool detail_loading_ = false;         // the log, report or comparison load, last frame
  bool launch_starting_ = false;
};

}  // namespace hefesto::shell::digital
