// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The time cursor of the reliability overlays (capability
// reliability-visualization, "Time scrubbing"; openspec/changes/
// m10-reliability design D12): the cursor of a dynamic IR run or of an EM
// run of a job, tied to the waveform viewer when that viewer shows the same
// job, and the "worst time" control.
//
// The run folder stores each node's maximum drop and its time, not the
// series (Q-RELIABILITY-41, proposed), so the overlays show the maximum
// over the window at every cursor position; values_follow() says so.
//
// Owner: VIS.

#pragma once

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "hefesto/reliability/vis/run_files.hpp"

namespace hefesto::reliability {

/// The time of the run's maximum drop; nullopt for a static or an EM run.
[[nodiscard]] std::optional<double> worst_time(const RunData& data);

class TimeCursor {
 public:
  /// What moves the waveform viewer's cursor.
  using Follower = std::function<void(std::string_view job, double time_s)>;

  explicit TimeCursor(const RunData& data);

  /// Whether the run has a time axis; the control is hidden otherwise.
  [[nodiscard]] bool enabled() const noexcept { return enabled_; }
  /// Whether the overlay's values change with the cursor.
  [[nodiscard]] static bool values_follow() noexcept { return false; }
  [[nodiscard]] const std::string& job() const noexcept { return job_; }
  [[nodiscard]] std::optional<double> time() const noexcept { return time_; }
  [[nodiscard]] std::optional<double> worst() const noexcept { return worst_; }

  /// Ties the waveform viewer to the cursor (empty: unties it).
  void link(Follower viewer) { viewer_ = std::move(viewer); }

  /// Moves the cursor, clamped to the run's window, and the viewer's.
  void move_to(double time_s);
  /// "Worst time": false, and nothing moves, when the run has none.
  bool move_to_worst();
  /// The viewer's cursor moved: followed when it shows the run's job.
  void viewer_moved(std::string_view job, double time_s);

 private:
  [[nodiscard]] double clamped(double time_s) const;

  bool enabled_ = false;
  std::string job_;
  std::optional<double> t1_;
  std::optional<double> t2_;
  std::optional<double> worst_;
  std::optional<double> time_;
  Follower viewer_;
};

}  // namespace hefesto::reliability
