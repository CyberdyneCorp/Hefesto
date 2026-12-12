// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Run-directory snapshots and progress (capability digital-flow-run "Run
// directory layout", "Progress reporting"; design D9; Q-DIGITAL-3, -21,
// -23). read_progress is pure over a snapshot; take_snapshot lists the run
// directory and stats the step files (no full re-read); RunWatcher keeps the
// incremental state between 250 ms polls (log tail, line counts, step
// first-seen times). Every file is optional: a missing one leaves its
// field empty, never an error.
//
// Owner: RUN.

#pragma once

#include <chrono>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/digital/run/host.hpp"
#include "hefesto/digital/run/launch.hpp"
#include "hefesto/digital/run/limits.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::digital::run {

/// One step of a bundled step list.
struct StepEntry {
  std::string id;                     // "OpenROAD.GlobalRouting"
  std::vector<std::string> gated_by;  // configuration flags that must all be true for it to run

  friend bool operator==(const StepEntry&, const StepEntry&) = default;
};

struct StepList {
  std::string version;
  std::string flow;
  std::vector<StepEntry> steps;
};

/// The bundled step list (assets/digital/librelane-<version>-steps.json,
/// embedded at build time) of a tested version and flow; nullptr for an
/// untested version or a flow without a list (indeterminate progress).
[[nodiscard]] const StepList* bundled_steps(std::string_view version, std::string_view flow);
/// Parses a step-list asset (schema 1) for `flow`; nullopt when malformed.
[[nodiscard]] std::optional<StepList> parse_step_list(std::string_view text, std::string_view flow);

/// The step-directory slug of a step id ("Run directory layout"): lower
/// case; characters other than letters, digits, `_`, `-`, `.` and spaces
/// removed; runs of spaces and dots replaced by `-`.
[[nodiscard]] std::string step_slug(std::string_view id);
/// `<NN>-<slug>` split; nullopt when the name does not start with digits and `-`.
[[nodiscard]] std::optional<std::pair<int, std::string>> parse_step_dir(std::string_view name);

struct StepDirInfo {
  int ordinal = 0;
  std::string slug;
  std::string name;       // the directory name, `<NN>-<slug>`
  bool started = false;   // config.json or state_in.json present
  bool finished = false;  // state_out.json present

  friend bool operator==(const StepDirInfo&, const StepDirInfo&) = default;
};

struct RunDirSnapshot {
  std::vector<StepDirInfo> steps;  // by ordinal
  bool has_final = false;          // final/ exists
  bool has_final_metrics = false;  // final/metrics.json exists
  std::uint64_t error_log_bytes = 0;
  std::uint64_t warning_log_bytes = 0;
  std::uint64_t flow_log_bytes = 0;
  /// Configuration flags read once from resolved.json (booleans only); the
  /// steps they gate off count as skipped (Q-DIGITAL-66).
  std::map<std::string, bool> flags;

  friend bool operator==(const RunDirSnapshot&, const RunDirSnapshot&) = default;
};

/// Lists `run_dir` (DIGITAL-RUN-018 above limits.step_dirs). A missing run
/// directory is an empty snapshot. resolved.json is read when `read_flags`.
[[nodiscard]] diag::Outcome<RunDirSnapshot> take_snapshot(platform::FileSystem& fs, const platform::Path& run_dir,
                                                          const RunLimits& limits = {}, bool read_flags = true);

struct RunProgress {
  std::optional<int> current_ordinal;  // the newest step directory
  std::string current_slug;
  std::string current_id;  // from the step list; "" when unknown
  std::size_t finished = 0;  // step directories with state_out.json
  std::size_t skipped = 0;   // user-skipped and gated-off steps (Q-DIGITAL-66)
  std::optional<std::size_t> total;
  std::optional<double> fraction;  // nullopt = indeterminate

  friend bool operator==(const RunProgress&, const RunProgress&) = default;
};

/// Progress over a snapshot: total from the step list restricted by
/// `--from`/`--to`/`--only`, fraction (finished + skipped) / total.
[[nodiscard]] RunProgress read_progress(const RunDirSnapshot& snapshot, const StepList* steps,
                                        const StepRestriction& restriction = {});

/// What a poll reports beyond progress.
struct WatchUpdate {
  RunProgress progress;
  std::chrono::milliseconds step_elapsed{0};  // since the current step directory was first seen
  std::string log_tail;                       // the last limits.log_tail_bytes of flow.log
  std::size_t warnings = 0;                   // lines of warning.log
  std::size_t errors = 0;                     // lines of error.log
  std::vector<std::pair<std::string, std::string>> metrics;  // newest state_out.json, value as JSON text
  std::vector<diag::Diagnostic> notes;        // limits reached while reading
};

/// The incremental watcher of one run (one per active run; the desktop job
/// host calls poll() every 250 ms off the UI thread).
class RunWatcher {
 public:
  RunWatcher(platform::FileSystem& fs, Pacer& pacer, platform::Path run_dir, const StepList* steps,
             StepRestriction restriction = {}, RunLimits limits = {});

  [[nodiscard]] WatchUpdate poll();

 private:
  void count_lines(const platform::Path& path, std::uint64_t& offset, std::size_t& lines);
  void update_tail(WatchUpdate& update);
  void read_metrics(WatchUpdate& update, const RunDirSnapshot& snapshot);

  platform::FileSystem& fs_;
  Pacer& pacer_;
  platform::Path run_dir_;
  const StepList* steps_;
  StepRestriction restriction_;
  RunLimits limits_;
  std::map<std::string, bool> flags_;
  bool flags_read_ = false;
  std::optional<int> seen_ordinal_;
  std::chrono::steady_clock::time_point seen_at_{};
  std::uint64_t flow_offset_ = 0;
  std::string tail_;
  std::uint64_t warning_offset_ = 0;
  std::uint64_t error_offset_ = 0;
  std::size_t warnings_ = 0;
  std::size_t errors_ = 0;
  std::optional<int> metrics_ordinal_;
  std::vector<std::pair<std::string, std::string>> metrics_;
};

}  // namespace hefesto::digital::run
