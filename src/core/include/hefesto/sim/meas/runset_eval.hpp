// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Measurements and specifications over a run set (capability simulation-
// measurements-and-statistics "Descriptive statistics", "Yield", "Result
// export", "Measurement and statistics command options"; simulation-corners
// "Pass and fail per corner", "Corner matrix"). The values come from each
// point's stored vectors, so adding a measurement or a specification never
// re-runs a simulation; a point whose waveforms were not kept is `stale` for
// a measurement it has no vector for. Everything runs in point-index order.
//
// The waveform viewer (task 17.2) reads the same evaluation for its run-set,
// corner, Monte Carlo and yield views.
//
// Owner: SIMMEAS (M9 R10, task 15.4).

#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/sim/engine/engine.hpp"
#include "hefesto/sim/meas/export.hpp"
#include "hefesto/sim/meas/meas.hpp"
#include "hefesto/sim/meas/stats.hpp"
#include "hefesto/sim/runset/runset.hpp"
#include "hefesto/sim/runset/verdict.hpp"

namespace hefesto::sim {

/// What evaluate_run_set knows of one point's job.
struct PointData {
  std::string state = "pending";      // the job state name, or `pending`
  bool completed = false;
  std::optional<std::vector<Vector>> vectors;  // nullopt: waveforms not kept (stale)
  std::vector<std::string> log;                 // the job log (debug cross-check)
};

using PointSource = std::function<PointData(std::size_t index, const JobId& job)>;

struct RunSetEvaluation {
  PointsTable points;                               // points.csv content
  std::vector<std::vector<MeasValue>> values;       // per point, per measurement
  std::vector<std::vector<SpecOutcome>> outcomes;   // per point, per specification (no_value when not applicable)
  std::vector<bool> counted;                        // points counted for yield and statistics
  std::vector<std::pair<std::string, std::vector<std::size_t>>> groups;  // per corner (level order), then `all`
  std::vector<diag::Diagnostic> warnings;           // the debug cross-check's
};

/// The dimension values of point `index` (`temp`, `supply`, parameter
/// names, `mc`) for expression measurements.
[[nodiscard]] DimensionValues point_dimension_values(const RunSet& run_set, std::size_t index);

/// The dimension names expressions may use for `run_set` (or, without one,
/// `temp`, `supply` and `mc`).
[[nodiscard]] std::vector<std::string> dimension_names(const std::vector<SweepDefinition>& sweeps);

/// Evaluates every point: measurements, specifications at the point's
/// corner, verdicts, counted points (Monte Carlo `-failed exclude` drops
/// failed samples; the nominal sample is shown but not counted) and the
/// statistics groups.
[[nodiscard]] RunSetEvaluation evaluate_run_set(const RunSet& run_set, const std::vector<Measurement>& measurements,
                                                const std::vector<CornerSpec>& specs, const PointSource& source);

/// The statistics rows of an evaluation (per group, then measurement).
[[nodiscard]] std::vector<StatisticsRow> run_set_statistics(const RunSetEvaluation& e,
                                                            const std::vector<Measurement>& measurements,
                                                            const std::vector<CornerSpec>& specs);

/// The run set's yield over the counted points (point verdicts).
[[nodiscard]] YieldInterval run_set_yield(const RunSetEvaluation& e);

/// The corner matrix of a run set with a corner dimension (one level per
/// corner; a corner with several points shows its worst values).
[[nodiscard]] CornerMatrix run_set_matrix(const RunSet& run_set, const RunSetEvaluation& e,
                                          const std::vector<Measurement>& measurements,
                                          const std::vector<CornerSpec>& specs, double marginal_threshold = 0.1);

}  // namespace hefesto::sim
