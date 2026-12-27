// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Decimated waveform drawing (capability simulation-ui-and-crossprobe,
// Requirement "Waveform rendering performance"): when a trace has more
// samples than a panel has pixel columns in its visible x range, each column
// holds the minimum and maximum of its samples, so a one-sample glitch stays
// visible at every zoom.
//
// Moved from the desktop shell's waveform_model.hpp in M9 (SIM-UI-03, task
// 17.2) so that the viewer's drawing (shell::WaveformPanel) and the
// headless `sim vector -columns` query compute the same spans; the shell
// re-exports these names.
//
// Owner: SHELL (views workstream), shared with SIMCMD.

#pragma once

#include <cstddef>
#include <utility>
#include <vector>

namespace hefesto::sim {

/// One pixel column of a decimated trace: the minimum and maximum of the
/// samples whose x falls in it. Adjacent columns are joined by the renderer.
struct ColumnSpan {
  std::size_t column = 0;
  double lo = 0.0;
  double hi = 0.0;

  friend bool operator==(const ColumnSpan&, const ColumnSpan&) = default;
};

/// What to draw of a trace in [x0, x1] over `columns` pixel columns: the
/// samples themselves (`points`, as x, y pairs in data units) when there are
/// no more of them in the range than columns, else one ColumnSpan per
/// column that holds samples. `x` is ascending.
struct TraceDrawing {
  bool decimated = false;
  std::vector<std::pair<double, double>> points;
  std::vector<ColumnSpan> spans;
};

[[nodiscard]] TraceDrawing decimate(const std::vector<double>& x, const std::vector<double>& y, double x0, double x1,
                                    std::size_t columns);

/// The pixel column (0 .. columns - 1) of `x` in [x0, x1] over `columns`
/// columns, as decimate assigns it. Requires x1 > x0 and columns > 0.
[[nodiscard]] std::size_t pixel_column(double x, double x0, double x1, std::size_t columns);

}  // namespace hefesto::sim
