// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Run-folder helpers of the `signoff` command (design D3 CMD, D11,
// Q-TAPEOUT-55, -56, -67): loading a stored run with the profile it ran
// with, the waiver store of a `signoff/` folder, rewriting a run's reports
// with a waiver evaluation, listing and deleting runs.
//
// Owner: CMD.

#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/signoff/profile/profile.hpp"
#include "hefesto/tapeout/signoff/run/run.hpp"
#include "hefesto/tapeout/signoff/waivers/waivers.hpp"

namespace hefesto::tapeout::signoff {

/// A run read back from its folder.
struct StoredRun {
  platform::Path folder;
  RunResult run;
  ChecklistProfile profile;
};

/// `<base>/<run_id>/results.json` and `profile.json`; without `run_id`, the
/// run `latest.json` names (TAPEOUT-SIGNOFF-603 when there is none).
[[nodiscard]] diag::Outcome<StoredRun> load_run(platform::FileSystem& files, const platform::Path& base,
                                                const std::optional<std::string>& run_id);

/// `<base>/waivers.json`, or an empty store when the file does not exist.
[[nodiscard]] diag::Outcome<WaiverStore> load_waivers(platform::FileSystem& files, const platform::Path& base);

/// Rewrites results.{json,md,xml} of `folder` with `waivers`.
[[nodiscard]] diag::Status rewrite_reports(platform::FileSystem& files, const platform::Path& folder,
                                           const RunResult& run, const ChecklistProfile& profile,
                                           const WaiverEvaluation& waivers);

/// The run ids under `base` (folders with a valid run id), sorted.
[[nodiscard]] std::vector<std::string> list_runs(platform::FileSystem& files, const platform::Path& base);

/// Removes `<base>/<run_id>/` and everything in it (TAPEOUT-SIGNOFF-604).
/// TAPEOUT-SIGNOFF-605 (warning): `what` of a run could not be written.
[[nodiscard]] diag::Diagnostic rewrite_warning(std::string_view what, const diag::Diagnostic& why);

[[nodiscard]] diag::Status delete_run(platform::FileSystem& files, const platform::Path& base, std::string_view run_id);

}  // namespace hefesto::tapeout::signoff
