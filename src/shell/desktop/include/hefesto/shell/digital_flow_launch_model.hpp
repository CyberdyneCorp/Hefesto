// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The installations sheet, the launch sheet and the consent dialog (board
// docs/design/mockups/DigitalFlowRun.dc.html pins 4-6; openspec/changes/
// m10-digital-flow task 10.3, design D9, D13, D14; capability
// digital-flow-run, requirements "Flow installation", "PDK selection
// through the PDK manager", "Launch" and "Consent and isolation"):
//
//   - DigitalFlowInstallationsModel: one row per registered installation
//     with its mode, location, recorded version and tested state (● tested,
//     ▲ untested, ■ unusable); Check version runs `--bare-version` (60 s
//     timeout) on the DigitalJobHost off the UI thread;
//   - DigitalFlowLaunchModel: installation, PDK and standard-cell library,
//     step range over the bundled step list, jobs, and the argument vector
//     of the preview (build_launch, no process), shown before the first
//     launch. Run goes through, in order, the untested-version warning
//     (once per installation and version, naming both versions) and the
//     consent dialog (first run of an installation version on a design);
//     the process starts only after both are accepted, through the run
//     service's start(), the only call that starts one. Declining leaves
//     nothing started.
//
// Toolkit-free and unit-tested. Owner: SHELL.

#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/shell/digital_flow_service.hpp"
#include "hefesto/shell/digital_job_host.hpp"

namespace hefesto::shell::digital {

// --- installations sheet -----------------------------------------------------------------------

struct InstallationRow {
  std::string id;
  std::string mode;      // "native", "nix", "container"
  std::string location;
  std::string version;   // "3.0.17", "checking…", "unknown"
  std::string state;     // "● tested", "▲ untested", "■ unusable"
  bool selected = false;
};

[[nodiscard]] std::string install_mode_text(InstallMode mode);

class DigitalFlowInstallationsModel {
 public:
  DigitalFlowInstallationsModel(FlowRunService& service, DigitalJobHost& host);
  ~DigitalFlowInstallationsModel();
  DigitalFlowInstallationsModel(const DigitalFlowInstallationsModel&) = delete;
  DigitalFlowInstallationsModel& operator=(const DigitalFlowInstallationsModel&) = delete;

  void refresh();
  [[nodiscard]] std::vector<InstallationRow> rows() const;
  void select(const std::string& id);
  [[nodiscard]] const Installation* selected() const;
  /// The selected installation's findings (DIGITAL-RUN-002 with its standard error).
  [[nodiscard]] std::vector<std::string> finding_lines() const;
  /// Queries the selected installation's version on the job host; false when busy or none.
  bool check_version();
  [[nodiscard]] bool checking() const noexcept { return checking_.has_value(); }

 private:
  FlowRunService& service_;
  DigitalJobHost& host_;
  std::vector<Installation> installs_;
  std::optional<std::string> selected_;
  std::optional<std::string> checking_;
  std::shared_ptr<std::optional<Installation>> pending_;
};

// --- launch sheet and consent ------------------------------------------------------------------

/// `starting`: the run service's start() runs on the job host (it re-queries
/// the version before the launch, so it never runs on the UI thread).
enum class LaunchPhase : std::uint8_t { editing, untested_warning, consent, started, refused, starting };

struct ConsentDialog {
  std::string title;              // "Run LibreLane on spm?"
  std::vector<std::string> facts; // executable, version, design, argument vector
  std::string statement;          // runs with your permissions, may access the network
  std::string accept;             // "Run"
  std::string decline;            // "Cancel"
};

/// The argument vector as one line for the sheet, each word quoted when it needs it.
[[nodiscard]] std::string argv_line(const std::vector<std::string>& argv);

class DigitalFlowLaunchModel {
 public:
  explicit DigitalFlowLaunchModel(FlowRunService& service) : service_(service) {}
  /// With a job host, start() runs on its worker (phase `starting` until the
  /// UI thread's poll delivers the end); without one it runs inline (tests).
  DigitalFlowLaunchModel(FlowRunService& service, DigitalJobHost& host) : service_(service), host_(&host) {}
  ~DigitalFlowLaunchModel();
  DigitalFlowLaunchModel(const DigitalFlowLaunchModel&) = delete;
  DigitalFlowLaunchModel& operator=(const DigitalFlowLaunchModel&) = delete;

  /// Opens the sheet for a design's configuration with the default choices.
  void open(const std::string& design_dir, const std::string& config_file);
  [[nodiscard]] const LaunchRequest& request() const noexcept { return request_; }

  [[nodiscard]] const std::vector<Installation>& installations() const noexcept { return installs_; }
  [[nodiscard]] const std::vector<PdkOption>& pdks() const noexcept { return pdks_; }
  [[nodiscard]] const std::vector<std::string>& steps() const noexcept { return steps_; }
  [[nodiscard]] std::vector<std::string> scls() const;
  bool set_installation(const std::string& id);
  bool set_pdk(const std::string& pdk);
  bool set_scl(const std::string& scl);
  /// Restricts the steps ("" = the start or the end); false for an unknown step.
  bool set_step_range(const std::string& from, const std::string& to);
  /// Jobs as typed: "" or a positive integer; false otherwise (nothing changes).
  bool set_jobs(const std::string& text);
  void set_resume(const std::string& tag);

  [[nodiscard]] const LaunchPreview& preview() const noexcept { return preview_; }
  [[nodiscard]] std::string argv_text() const { return argv_line(preview_.argv); }
  [[nodiscard]] std::vector<std::string> finding_lines() const;
  [[nodiscard]] bool can_run() const;

  /// Run: the untested-version warning, then consent, then the start.
  LaunchPhase run();
  [[nodiscard]] LaunchPhase phase() const noexcept { return phase_; }
  /// The warning's text naming the installation's and the tested versions.
  [[nodiscard]] std::string untested_text() const;
  LaunchPhase confirm_untested();
  [[nodiscard]] std::optional<ConsentDialog> consent_dialog() const;
  /// Records consent (user settings) and starts the run.
  LaunchPhase accept_consent();
  /// Back to the sheet; nothing starts.
  void decline();
  [[nodiscard]] const std::optional<RunHandle>& started() const noexcept { return started_; }
  [[nodiscard]] const std::vector<Finding>& start_findings() const noexcept { return start_findings_; }

 private:
  [[nodiscard]] const Installation* installation() const;
  void update_preview();
  LaunchPhase consent_or_start();
  LaunchPhase start();

  void started(std::optional<RunHandle> handle, std::vector<Finding> findings);

  FlowRunService& service_;
  DigitalJobHost* host_ = nullptr;
  LaunchRequest request_;
  std::vector<Installation> installs_;
  std::vector<PdkOption> pdks_;
  std::vector<std::string> steps_;
  LaunchPreview preview_;
  LaunchPhase phase_ = LaunchPhase::editing;
  std::optional<ConsentFacts> facts_;
  std::optional<RunHandle> started_;
  std::vector<Finding> start_findings_;
};

}  // namespace hefesto::shell::digital
