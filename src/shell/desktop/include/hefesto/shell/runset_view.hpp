// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The run-set, corner, Monte Carlo and yield views of the waveform viewer
// (M9 R11, task 17.2; DESIGN board docs/design/mockups/Waveforms.dc.html,
// pin 11; capabilities simulation-sweeps, simulation-corners "Corner
// matrix", simulation-monte-carlo, simulation-measurements-and-statistics
// "Descriptive statistics", "Yield", "Histograms"). The numbers are those of
// `sim stats` and `sim spec`: sim::evaluate_run_set over each point's
// stored vectors (sim/meas/runset_eval.hpp), so a view never runs a
// simulation.
//
//   run-set table   Point | State | <measurement>... | Spec   (one row per
//                   point; a state's shape ● done, ▲ running, ■ failed,
//                   ◆ queued/pending/cancelled; Spec ● pass, ■ fail, –)
//   corner states   Corner | Verdict | <column>...  (sim::run_set_matrix,
//                   when the run set has a corner dimension)
//   Monte Carlo     the histogram of the first measurement with a
//                   specification (else the first measurement) over the
//                   counted samples, with the specification's limits
//   spec and yield  one row per specification (`tpd < 60p`, passes of the
//                   counted points) and the run set's yield line
//                   `yield 97.0 % (970 / 1000) · tpd < 60p`
//
// Toolkit-free and unit-tested (tests/unit/shell/runset_view_test.cpp); the
// card that draws it is runset_panel.hpp.
//
// Owner: SHELL (M9 R11, VIEWS).

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/sim/meas/runset_eval.hpp"
#include "hefesto/sim/session.hpp"

namespace hefesto::shell {

struct RunSetPointRow {
  std::string point;  // the point's label: its corner, else its dimension labels, else its index
  std::string state;  // `● done`, `▲ running`, `■ failed`, `◆ queued`, ...
  std::vector<std::string> values;  // per measurement (sim::format_si, `–` for no value)
  std::string spec;                 // `● pass`, `■ fail`, or `–` (no specification or not final)
};

struct CornerStateRow {
  std::string corner;
  std::string verdict;  // pass, fail, error, pending
  std::vector<std::string> cells;  // mark symbol and value per column
};

struct HistogramBar {
  double lo = 0.0;
  double hi = 0.0;
  std::size_t count = 0;
};

struct HistogramView {
  std::string measurement;
  std::vector<HistogramBar> bars;
  std::vector<double> limits;  // the specification's limit values (lines on the plot)
  std::string summary;         // `n = 1000 · mean 41.2p · σ 3.1p`
};

struct SpecYieldRow {
  std::string measurement;
  std::string limit;  // `< 60p`, `> 1`, `1 .. 2`, `40p ± 5p`
  std::string passes;  // `970 / 1000`
  std::string yield;   // `97.0 %` or `–`
};

struct RunSetView {
  std::string run_set;  // the run set's id; empty when the session has none
  std::string testbench;
  std::string notice;   // why a part is empty
  std::vector<std::string> columns;  // Point, State, the measurements, Spec
  std::vector<RunSetPointRow> rows;
  std::vector<std::string> corner_columns;  // Corner, Verdict, the matrix columns
  std::vector<CornerStateRow> corners;
  std::optional<HistogramView> histogram;
  std::vector<SpecYieldRow> specs;
  std::string yield_line;  // empty without specifications
};

/// `sim stats`' point data: a point's job record, else its stored raw file.
[[nodiscard]] sim::PointSource session_point_source(const sim::Session& session);

/// The views of run set `id` (empty: the newest run set of the session).
[[nodiscard]] RunSetView runset_view(const sim::Session& session, std::string_view id = {});

/// The same with the point data of `source` (tests).
[[nodiscard]] RunSetView runset_view(const sim::Session& session, std::string_view id, const sim::PointSource& source);

/// The limit text of a specification: `< 60p`, `> 1`, `1 .. 2`, `40p ± 5p`.
[[nodiscard]] std::string limit_text(const sim::Limit& limit);

}  // namespace hefesto::shell
