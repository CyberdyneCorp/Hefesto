// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Run directory management (capability digital-flow-run "Run directory
// management"; design D9): the runs of a design, newest first; delete and
// cleanup only after the caller's confirmation; never more than one run per
// design (DIGITAL-RUN-006).
//
// Owner: RUN.

#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/digital/run/limits.hpp"
#include "hefesto/digital/run/records.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::digital::run {

struct RunSummary {
  std::string tag;
  std::string label;   // "" when none
  bool kept = false;
  std::string status;  // from hefesto-run.json; "unknown" for a run started outside Hefesto
  std::string started;
  std::string ended;
  std::string version;  // LibreLane
  std::string pdk;      // variant
  std::optional<std::filesystem::file_time_type> modified;

  friend bool operator==(const RunSummary&, const RunSummary&) = default;
};

/// `<design>/runs/*/`, newest first by directory modification time (then
/// tag, descending). DIGITAL-RUN-018 above limits.runs_listed. Disk usage is
/// not computed here (run_disk_usage, in the background).
[[nodiscard]] diag::Outcome<std::vector<RunSummary>> list_runs(platform::FileSystem& fs,
                                                               const platform::Path& design_dir,
                                                               const RunLimits& limits = {});

/// Bytes under a run directory (symbolic links not followed).
[[nodiscard]] diag::Outcome<std::uint64_t> run_disk_usage(platform::FileSystem& fs, const platform::Path& dir,
                                                          const RunLimits& limits = {});

/// Deletes the run directory and Hefesto's data of the run (labels, kept
/// mark, `.hefesto/runs/<tag>/`); the caller has confirmed. Symbolic links
/// are removed, never followed.
[[nodiscard]] diag::Status delete_run(platform::FileSystem& fs, const platform::Path& design_dir, std::string_view tag,
                                      const RunLimits& limits = {});

/// The largest age `flow cleanup` takes, in days (Q-DIGITAL-74: a crafted
/// value must not overflow the file clock).
inline constexpr int kMaxCleanupDays = 36'500;

/// The runs a cleanup proposes: not kept, not active, and modified more than
/// `days` days before `now`. `days` is clamped to 0..kMaxCleanupDays.
[[nodiscard]] std::vector<std::string> cleanup_candidates(const std::vector<RunSummary>& runs, int days,
                                                          std::filesystem::file_time_type now);

}  // namespace hefesto::digital::run
