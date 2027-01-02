// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// What the desktop Sign-off panel does, without a toolkit (capability
// tapeout-signoff-checklist "Sign-off panel"; openspec/changes/
// m13-tapeout-signoff/design.md D15, tasks.md 16.2; Q-TAPEOUT-68, -324):
//
// - the panel's settings: the file to check, the profile and the `signoff/`
//   folder (`-out`); the profile picker's list (generic, then program ids);
// - Run on a worker thread through run_with_arguments (the same path as
//   `signoff run`), with per-item progress and Cancel (the run's own cancel
//   flag, RunControls); poll() reports a finished run once, with the
//   equivalent `signoff run` line the panel echoes in the Console;
// - the run history (`signoff list`), loading a stored run with its
//   waivers into the SignoffPanelModel;
// - the command lines of the waive and attach dialogs, run by the panel
//   through the console so that they are logged and replayable;
// - the report folder to open.
//
// The iPadOS shell can reuse it; it holds no toolkit type.
//
// Owner: SHELL (m13-tapeout-signoff round 3).

#pragma once

#include <atomic>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/tapeout/fill/cell/written.hpp"
#include "hefesto/tapeout/signoff/providers/provider.hpp"
#include "hefesto/tapeout/signoff/view/panel_model.hpp"

namespace hefesto::tapeout::signoff {

struct PanelSettings {
  std::string input;                     // the file to check
  std::string profile = "generic-sky130";
  std::string out = "signoff";           // the run folders' base (`-out`)
};

/// A run the worker finished: the line to echo and its one-line result.
struct FinishedRun {
  std::string command;  // `signoff run ...`, as typed
  std::string result;   // "<run id>: ready", "... not ready", or the error
  bool ok = false;
};

/// `text` as one Tcl word: unchanged when plain, else in braces, or in
/// double quotes with escapes when its braces do not balance.
[[nodiscard]] std::string tcl_word(std::string_view text);

class SignoffPanelSession {
 public:
  SignoffPanelSession(platform::PlatformServices services, bool magic_compat);
  ~SignoffPanelSession();
  SignoffPanelSession(const SignoffPanelSession&) = delete;
  SignoffPanelSession& operator=(const SignoffPanelSession&) = delete;

  [[nodiscard]] PanelSettings& settings() noexcept { return settings_; }
  [[nodiscard]] const PanelSettings& settings() const noexcept { return settings_; }
  /// The profile picker's entries: the generic profiles, then the built-in
  /// program profiles.
  [[nodiscard]] static std::vector<std::string> profile_ids();

  /// Registers a run's providers (RunControls::providers), on the worker.
  using RegisterProviders = std::function<void(ProviderRegistry&)>;
  /// `capture` is called on the caller's thread each time a run starts; it
  /// copies what the run's providers need of the user's session and returns
  /// their registration, which runs on the worker and must not use the
  /// session (m10-reliability: the em-ir item).
  void set_session_providers(std::function<RegisterProviders()> capture) { capture_ = std::move(capture); }

  /// Starts a run of the settings' file and profile; false when a run is
  /// going or no file is set. `written`: the session's `gds write` records
  /// (EditorState::written_layouts, Q-TAPEOUT-344), as `signoff run` uses.
  bool start_run(std::shared_ptr<const fill::WrittenLayouts> written = nullptr);
  /// Sets the running run's cancel flag (the run ends `incomplete`).
  void cancel();
  [[nodiscard]] bool busy() const noexcept;
  /// Moves the worker's progress into the model and, once a run ended,
  /// reloads the latest run and returns what to echo.
  [[nodiscard]] std::optional<FinishedRun> poll();
  /// Waits for a running worker (tests, teardown).
  void wait();

  /// The stored run ids, newest first.
  [[nodiscard]] std::vector<std::string> history() const;
  /// Loads run `run_id` (latest when empty) with the waivers of the folder.
  diag::Status load(const std::optional<std::string>& run_id = std::nullopt);
  [[nodiscard]] const std::string& run_id() const noexcept { return run_id_; }
  [[nodiscard]] SignoffPanelModel& model() noexcept { return model_; }
  [[nodiscard]] const SignoffPanelModel& model() const noexcept { return model_; }

  /// `signoff run -profile P -out O FILE`.
  [[nodiscard]] std::string run_command() const;
  /// `signoff waive ITEM [-marker K] -reason R -out O -run ID` for the
  /// selected item (K is 1-based); nullopt without a selection or reason.
  [[nodiscard]] std::optional<std::string> waive_command(const std::string& reason,
                                                         std::optional<std::size_t> marker) const;
  /// `signoff attach ITEM REPORT -out O -run ID`; nullopt without a
  /// selection or a report path.
  [[nodiscard]] std::optional<std::string> attach_command(const std::string& report) const;
  /// The loaded run's folder (the base when none is loaded).
  [[nodiscard]] platform::Path report_folder() const;

 private:
  struct Worker;

  platform::PlatformServices services_;
  bool magic_compat_ = true;
  std::function<RegisterProviders()> capture_;
  PanelSettings settings_;
  SignoffPanelModel model_;
  std::string run_id_;
  std::unique_ptr<Worker> worker_;
};

}  // namespace hefesto::tapeout::signoff
