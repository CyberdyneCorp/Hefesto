// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Running hefesto-cli sessions for the harness (tasks 16.1, 16.2;
// Q-PLUGIN-65). Each test file gets its own session, run in process through
// hefesto::cli::run (the same core and argument handling as hefesto-cli),
// in a fresh copy of the test file's folder: the copy is the session's
// working directory and project folder, so the test's fixtures and golden
// files are inside the sandbox's granted root and nothing is written next to
// the sources. The session runs `-T <tech>`, the prelude, the test file and
// the epilogue as script files, with --diagnostics=json written to
// `.hftest/diagnostics.jsonl`. A watchdog ends the process with status 3 when
// a session runs past the timeout.
//
// Owner: HARNESS.

#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "options.hpp"
#include "plugin_dir.hpp"
#include "results.hpp"

namespace hefesto::plugin_test {

inline constexpr int kExitHang = 3;

struct SessionPlan {
  std::filesystem::path work;              // the work folder (created by the caller)
  std::vector<std::string> scripts;        // script files, relative to work
  std::vector<std::string> extra_args;     // e.g. --script-time-limit
  bool capture_diagnostics = true;         // false: diagnostics go to /dev/null (fuzz)
  std::uint32_t timeout = 300;             // seconds
  std::string label;                       // named by the watchdog
};

struct SessionOutcome {
  int exit_status = 0;
  double seconds = 0.0;
};

/// The hefesto-cli arguments of one session.
[[nodiscard]] std::vector<std::string> session_arguments(const Options& options, const PluginUnderTest& plugin,
                                                         const SessionPlan& plan);

/// Runs one session in `plan.work` (which becomes the working directory for
/// the duration of the call).
[[nodiscard]] SessionOutcome run_session(const Options& options, const PluginUnderTest& plugin,
                                         const SessionPlan& plan);

/// A fresh work folder `<base>/<stem>-<pid>-<index>` holding a copy of
/// `source_dir` (nothing when empty) and `.hftest/` with the prelude and
/// epilogue.
[[nodiscard]] std::filesystem::path make_work_folder(const Options& options, const std::filesystem::path& source_dir,
                                                     const std::string& stem, std::size_t index);

/// For its lifetime HEFESTO_STATE_DIR names a fresh folder of the harness's
/// own (`<temp>/hefesto-plugin-test-state-<pid>`); the previous value is
/// restored and the folder removed afterwards. The sessions then never touch
/// the user's app state (the plugin breadcrumb file, state.json), so a test
/// session that hangs or crashes leaves no record for the user's next real
/// session to report as a crash.
class PrivateStateDir {
 public:
  PrivateStateDir();
  ~PrivateStateDir();
  PrivateStateDir(const PrivateStateDir&) = delete;
  PrivateStateDir& operator=(const PrivateStateDir&) = delete;
  PrivateStateDir(PrivateStateDir&&) = delete;
  PrivateStateDir& operator=(PrivateStateDir&&) = delete;

  [[nodiscard]] const std::filesystem::path& path() const noexcept { return path_; }

 private:
  std::filesystem::path path_;
  std::optional<std::string> previous_;
};

/// Runs one test file and judges its records.
[[nodiscard]] FileResult run_test_file(const Options& options, const PluginUnderTest& plugin,
                                       const std::filesystem::path& test, std::size_t index);

}  // namespace hefesto::plugin_test
