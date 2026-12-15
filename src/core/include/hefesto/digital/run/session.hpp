// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Starting, watching, cancelling and ending runs (capability
// digital-flow-run "Launch", "Resuming a run", "Run status", "Cancellation",
// "Run directory management", "Reproducibility record", "Consent and
// isolation", "Platform availability"; design D9, D13). The `flow`
// commands, `hefesto-cli --flow-run` and the desktop job host all go
// through prepare_run / launch_run / finish_run, so every launch passes the
// same gate: platform, root refusal, one run per design and the global
// limit, installation version, PDK, input limits, consent.
//
// FlowRuntime is the process-wide state of the flow: the process host the
// front end installed (none: every launch answers DIGITAL-RUN-001), the
// pacer, the platform flag, the preferences file, the login environment
// captured once per session, and the runs this process started.
//
// Owner: RUN.

#pragma once

#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/app/settings_stack.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/digital/install/install.hpp"
#include "hefesto/digital/platform.hpp"
#include "hefesto/digital/run/host.hpp"
#include "hefesto/digital/run/launch.hpp"
#include "hefesto/digital/run/limits.hpp"
#include "hefesto/digital/run/records.hpp"
#include "hefesto/digital/run/status.hpp"
#include "hefesto/platform/clock.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::digital::run {

struct ActiveRun {
  platform::Path design_dir;
  std::string tag;
  ProcessHandle handle;
  bool cancelled = false;
};

class FlowRuntime {
 public:
  FlowRuntime();

  /// The front end's process host (platform_posix::PosixFlowProcessHost on
  /// Linux and macOS); nullptr restores the unsupported one.
  /// Set at start-up; the pointers are read and written under the mutex, and
  /// a replaced host stays alive while a call holds a reference to it only if
  /// that caller keeps the shared pointer (shared_host()).
  void set_host(std::shared_ptr<FlowProcessHost> host);
  void set_pacer(std::shared_ptr<Pacer> pacer);
  [[nodiscard]] FlowProcessHost& host() const { return *shared_host(); }
  [[nodiscard]] Pacer& pacer() const { return *shared_pacer(); }
  [[nodiscard]] std::shared_ptr<FlowProcessHost> shared_host() const;
  [[nodiscard]] std::shared_ptr<Pacer> shared_pacer() const;

  HostPlatform platform = build_platform();
  platform::Path preferences;  // "" = <default storage>/preferences.json
  platform::Path scratch;      // "" = <default storage>/flow (version query and login shell output)
  RunLimits limits;

  [[nodiscard]] platform::Path preferences_path() const;
  [[nodiscard]] platform::Path scratch_path() const;

  /// The login environment, captured on first use (Q-DIGITAL-24); a failure
  /// leaves the host's own environment and a DIGITAL-RUN-024 warning in `notes`.
  /// Thread-safe: concurrent first callers wait for one capture.
  [[nodiscard]] Environment login_environment(platform::FileSystem& fs, std::vector<diag::Diagnostic>& notes);
  /// Tests: a fixed login environment.
  void set_login_environment(Environment env);

  // The runs this process started or re-attached (guarded by the mutex).
  [[nodiscard]] std::optional<ActiveRun> active_on(const platform::Path& design_dir) const;
  [[nodiscard]] std::size_t active_count() const;
  void add_active(ActiveRun run);
  void remove_active(const platform::Path& design_dir);
  void mark_cancelled(const platform::Path& design_dir);

 private:
  std::shared_ptr<FlowProcessHost> host_;
  std::shared_ptr<Pacer> pacer_;
  std::mutex login_mutex_;  // guards login_env_ and login_notes_ (held during the capture)
  std::optional<Environment> login_env_;
  std::vector<diag::Diagnostic> login_notes_;
  mutable std::mutex mutex_;  // guards host_, pacer_ and active_
  std::map<std::string, ActiveRun> active_;
};

/// The process-wide runtime (front ends configure it at start-up).
[[nodiscard]] FlowRuntime& flow_runtime();

/// Asks the user a yes/no question (consent, untested version, PDK commit,
/// rerun or resume differences); `code` names the warning. False = declined
/// or nobody can be asked.
using Confirm = std::function<bool(std::string_view code, const std::string& question)>;

/// What `flow run` / `--flow-run` asks for.
struct LaunchOptions {
  std::string installation;  // "" = the only (or first) registered installation
  std::string tag;           // "" = a new tag from the clock
  std::optional<std::string> flow;
  StepRestriction steps;
  std::optional<unsigned> jobs;
  std::string pdk;            // variant; "" = PDK in the record (rerun/resume), else sky130A
  std::string scl;
  std::string pdk_commit;     // "" = the enabled version
  std::optional<std::string> rerun_of;  // "rerun with the same settings" of this tag
  bool resume = false;                  // resume `tag`
  std::vector<std::string> macro_dirs;  // container mounts outside the design directory
};

/// Sets one run option of `flow run` / `--flow-run` (`-tag`, `-flow`,
/// `-from`, `-to`, `-skip` (repeated), `-only`, `-j`, `-pdk`, `-scl`,
/// `-install`, `-rerun`, `-resume`); false for an unknown name or a bad value.
[[nodiscard]] bool set_run_option(LaunchOptions& options, std::string_view name, const std::string& value);

/// Everything a launch needs, decided before anything is written.
struct PreparedRun {
  install::Installation installation;
  RunRequest request;
  PdkChoice pdk;
  FlowLaunch launch;
  RunRecord record;
  std::vector<diag::Diagnostic> notes;  // warnings confirmed or shown, information notes
};

struct PrepareInputs {
  platform::FileSystem& fs;
  platform::Clock& clock;
  app::SettingsStack& settings;
  const PdkInventory& pdks;
  platform::Path design_dir;  // or a configuration file inside it
  LaunchOptions options;
  Confirm confirm;
  /// false: confirmations count for this launch only (hefesto-cli
  /// --flow-run); consent and untested-version confirmations are not stored.
  bool remember = true;
};

/// The configuration file of a design directory (config.json, config.yaml,
/// config.yml, else config.tcl); `path` may name the file itself.
/// DIGITAL-CONFIG-002 when there are several, DIGITAL-CONFIG-001 (from
/// config::find_design_config) when there is none.
[[nodiscard]] diag::Outcome<platform::Path> find_config(platform::FileSystem& fs, const platform::Path& path);

/// Checks and decides a launch; writes nothing and starts nothing except
/// the version query (and the login shell on first use). Consent and the
/// warnings go through `confirm`; a declined one fails with its code.
[[nodiscard]] diag::Outcome<PreparedRun> prepare_run(FlowRuntime& runtime, PrepareInputs inputs);

/// Writes hefesto-run.json and the per-run data folder, starts the process,
/// writes process.json and registers the run as active.
[[nodiscard]] diag::Outcome<ActiveRun> launch_run(FlowRuntime& runtime, platform::FileSystem& fs,
                                                  platform::Clock& clock, PreparedRun& prepared);

/// Classifies an ended run and completes its hefesto-run.json (status,
/// exit status, end time); removes it from the active runs.
[[nodiscard]] diag::Outcome<RunRecord> finish_run(FlowRuntime& runtime, platform::FileSystem& fs,
                                                  platform::Clock& clock, const platform::Path& design_dir,
                                                  std::string_view tag, std::optional<int> exit_status,
                                                  bool cancelled);

/// The live process of a run: this process's handle, else a re-attach by
/// process.json (PID and start time, Q-DIGITAL-23); nullopt when it is not
/// running.
[[nodiscard]] std::optional<ProcessHandle> live_process(FlowRuntime& runtime, platform::FileSystem& fs,
                                                        const platform::Path& design_dir, std::string_view tag);

/// The tag of a run on the design whose process is alive, if any
/// (this process's runs, then the records marked running).
[[nodiscard]] std::optional<std::string> active_tag(FlowRuntime& runtime, platform::FileSystem& fs,
                                                    const platform::Path& design_dir);

/// Cancels a run (cancel_sequence on its group), keeps its directory and
/// marks it cancelled. DIGITAL-RUN-006 when the run is not active.
[[nodiscard]] diag::Outcome<CancelResult> cancel_run(FlowRuntime& runtime, platform::FileSystem& fs,
                                                     platform::Clock& clock, const platform::Path& design_dir,
                                                     std::string_view tag);

/// The status of a run now: running while its process lives, the recorded
/// status once ended (a run that ended while detached is classified and its
/// record completed on the way).
struct StatusReport {
  RunStatus status = RunStatus::failed;
  RunProgress progress;
  std::optional<int> exit_status;
  bool attached = false;  // a live process was found
};
[[nodiscard]] diag::Outcome<StatusReport> run_status(FlowRuntime& runtime, platform::FileSystem& fs,
                                                     platform::Clock& clock, const platform::Path& design_dir,
                                                     std::string_view tag);

/// Waits for an attached run to end, polling every 250 ms and calling
/// `on_update` with each watcher update; returns the ended record.
[[nodiscard]] diag::Outcome<RunRecord> watch_until_end(FlowRuntime& runtime, platform::FileSystem& fs,
                                                       platform::Clock& clock, const ActiveRun& run,
                                                       const std::function<void(const WatchUpdate&)>& on_update);

/// A run directory `<design>/runs/<tag>` split into design and tag;
/// DIGITAL-RUN-018 for anything else.
[[nodiscard]] diag::Outcome<std::pair<platform::Path, std::string>> split_run_dir(const platform::Path& run_dir);

}  // namespace hefesto::digital::run
