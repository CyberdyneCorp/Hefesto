// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The adapter of FlowRunService over the core RUN modules digital/install/
// and digital/run/ (openspec/changes/m10-digital-flow task 10.4, design D9,
// D13; capability digital-flow-run, requirements "Flow installation",
// "PDK selection through the PDK manager", "Launch", "Consent and
// isolation", "Progress reporting", "Run status", "Cancellation"):
//
//   installations   read_installations of the user settings, with the
//                   tested set (Q-DIGITAL-19) and the untested confirmations
//   query_version   install::query_version (60 s timeout) on a job host
//                   worker; the new version is written to the settings on the
//                   next UI-thread call (the worker never touches them)
//   preview         build_launch without a process: the PDK chosen from the
//                   store (select_pdk), the next tag, an empty environment
//                   (the login shell is not started for a preview)
//   consent         run::has_consent / record_consent (user settings,
//                   persisted to the preferences file)
//   start           prepare_run + launch_run, the only call that starts the
//                   flow; prepare_run re-queries the version, so it runs on a
//                   job host worker over a copy of the settings taken on the UI
//                   thread; the warnings the launch sheet showed (DIGITAL-RUN-005)
//                   count as confirmed by Run, any other question declines
//   poll            run_status (finish_run classifies an ended run) plus one
//                   core RunWatcher per run (log tail, counts, metrics); the
//                   watcher's worker calls it every 250 ms
//   signal          one signal to the run's process group (the progress
//                   model escalates interrupt, terminate, kill, Q-DIGITAL-26);
//                   the run is marked cancelled in the runtime first
//   reattach        active_tag (this process's runs, then process.json with
//                   PID and start time, Q-DIGITAL-23)
//
// install_desktop_flow_host() installs platform_posix::PosixFlowProcessHost
// in the process-wide FlowRuntime, as hefesto-cli does; the desktop calls it
// once at start-up.
//
// Toolkit-free; tested against tools/golden/fake_librelane/fake_librelane.py
// through FAKE_LIBRELANE_SCENARIO in tests/unit/digital/shell/
// digital_flow_run_service_test.cpp (no real LibreLane). Owner: SHELL.

#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/shell/digital_flow_service.hpp"

namespace hefesto::editor {
struct EditorState;
}
namespace hefesto::platform {
class FileSystem;
class Clock;
}  // namespace hefesto::platform

namespace hefesto::shell::digital {

/// Installs the POSIX flow process host (desktop start-up).
void install_desktop_flow_host();

class CoreFlowRunService final : public FlowRunService {
 public:
  /// `editor`: the session whose user settings hold the installations,
  /// consent and the `pdk-root`; read and written on the UI thread only.
  CoreFlowRunService(editor::EditorState& editor, platform::FileSystem& files, platform::Clock& clock);
  ~CoreFlowRunService() override;
  CoreFlowRunService(const CoreFlowRunService&) = delete;
  CoreFlowRunService& operator=(const CoreFlowRunService&) = delete;

  [[nodiscard]] std::vector<Installation> installations() override;
  [[nodiscard]] std::vector<std::string> tested_versions() override;
  [[nodiscard]] Installation query_version(const std::string& id) override;
  void confirm_untested(const std::string& id, const std::string& version) override;
  [[nodiscard]] std::vector<PdkOption> pdks() override;
  [[nodiscard]] std::vector<std::string> steps(const std::string& installation) override;
  [[nodiscard]] LaunchPreview preview(const LaunchRequest& request) override;
  [[nodiscard]] ConsentFacts consent_facts(const LaunchRequest& request) override;
  [[nodiscard]] bool has_consent(const LaunchRequest& request) override;
  void record_consent(const LaunchRequest& request) override;
  [[nodiscard]] std::optional<RunHandle> start(const LaunchRequest& request, std::vector<Finding>& findings) override;
  [[nodiscard]] RunSnapshot poll(const RunHandle& run) override;
  ServiceResult signal(const RunHandle& run, RunSignal signal) override;
  void mark_cancelled(const RunHandle& run) override;
  [[nodiscard]] std::optional<RunHandle> reattach(const std::string& design_dir) override;
  void detach(const RunHandle& run) override;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace hefesto::shell::digital
