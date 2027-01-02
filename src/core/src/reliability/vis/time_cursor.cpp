// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The time cursor (vis/time_cursor.hpp).
//
// Owner: VIS.

#include "hefesto/reliability/vis/time_cursor.hpp"

#include <algorithm>
#include <cmath>

#include <nlohmann/json.hpp>

namespace hefesto::reliability {

namespace {

bool is_dynamic_ir(const StoredRun& run) {
  const auto mode = run.run.find("mode");
  return run.kind == RunKind::irdrop && mode != run.run.end() && *mode == "dynamic";
}

std::string job_of(const StoredRun& run) {
  return run.staleness.signal_job.empty() ? run.staleness.job : run.staleness.signal_job;
}

}  // namespace

std::optional<double> worst_time(const RunData& data) {
  if (!is_dynamic_ir(data.run)) {
    return std::nullopt;
  }
  const auto worst = std::max_element(data.nodes.begin(), data.nodes.end(),
                                      [](const NodeRow& a, const NodeRow& b) { return a.drop_v < b.drop_v; });
  return worst == data.nodes.end() ? std::nullopt : std::optional{worst->time_s};
}

TimeCursor::TimeCursor(const RunData& data) : job_(job_of(data.run)), worst_(worst_time(data)) {
  enabled_ = is_dynamic_ir(data.run) || (data.run.kind == RunKind::em && !job_.empty());
  follows_ = is_dynamic_ir(data.run) && data.series.has_value();
  const auto window = data.run.run.find("window");
  if (window != data.run.run.end() && window->is_array() && window->size() == 2) {
    t1_ = (*window)[0].is_number() ? std::optional{(*window)[0].get<double>()} : std::nullopt;
    t2_ = (*window)[1].is_number() ? std::optional{(*window)[1].get<double>()} : std::nullopt;
  }
}

double TimeCursor::clamped(double time_s) const {
  const double low = t1_ ? std::max(time_s, *t1_) : time_s;
  return t2_ ? std::min(low, *t2_) : low;
}

void TimeCursor::move_to(double time_s) {
  if (!enabled_ || !std::isfinite(time_s)) {
    return;
  }
  time_ = clamped(time_s);
  if (viewer_ && !job_.empty()) {
    viewer_(job_, *time_);
  }
}

bool TimeCursor::move_to_worst() {
  if (!enabled_ || !worst_) {
    return false;
  }
  move_to(*worst_);
  return true;
}

void TimeCursor::viewer_moved(std::string_view job, double time_s) {
  if (enabled_ && job == job_ && std::isfinite(time_s)) {
    time_ = clamped(time_s);  // the viewer is not told: it moved first
  }
}

}  // namespace hefesto::reliability
