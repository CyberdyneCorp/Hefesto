// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Decimated waveform drawing (hefesto/sim/result/decimate.hpp).
//
// Owner: SHELL (views workstream), shared with SIMCMD.

#include "hefesto/sim/result/decimate.hpp"

#include <algorithm>
#include <cstddef>

namespace hefesto::sim {

std::size_t pixel_column(double x, double x0, double x1, std::size_t columns) {
  const double scale = static_cast<double>(columns) / (x1 - x0);
  return std::min(columns - 1, static_cast<std::size_t>((x - x0) * scale));
}

TraceDrawing decimate(const std::vector<double>& x, const std::vector<double>& y, double x0, double x1,
                      std::size_t columns) {
  TraceDrawing out;
  const std::size_t n = std::min(x.size(), y.size());
  if (n == 0 || columns == 0 || !(x1 > x0)) return out;
  const auto end = x.begin() + static_cast<std::ptrdiff_t>(n);
  const auto first = static_cast<std::size_t>(std::lower_bound(x.begin(), end, x0) - x.begin());
  const auto last = static_cast<std::size_t>(std::upper_bound(x.begin(), end, x1) - x.begin());
  if (last - first <= columns) {
    for (std::size_t i = first; i < last; ++i) out.points.emplace_back(x[i], y[i]);
    return out;
  }
  out.decimated = true;
  for (std::size_t i = first; i < last; ++i) {
    const std::size_t column = pixel_column(x[i], x0, x1, columns);
    if (out.spans.empty() || out.spans.back().column != column) {
      out.spans.push_back(ColumnSpan{column, y[i], y[i]});
      continue;
    }
    ColumnSpan& span = out.spans.back();
    span.lo = std::min(span.lo, y[i]);
    span.hi = std::max(span.hi, y[i]);
  }
  return out;
}

}  // namespace hefesto::sim
