// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Specifications and statistics over a run set (capability simulation-
// measurements-and-statistics "Specifications", "Descriptive statistics",
// "Yield", "Process capability", "Histograms", "Correlation",
// "Platform-independent statistics"). Every sum runs in point-index order
// with Neumaier compensation, so a table gives bit-identical results on
// every platform and for any worker count.
//
// Owner: SIMMEAS (M9 R10, task 15.4).

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/sim/meas/meas.hpp"
#include "hefesto/sim/runset/verdict.hpp"

namespace hefesto::sim {

/// Neumaier-compensated sum; add values in point-index order.
class CompensatedSum {
 public:
  void add(double x) noexcept;
  [[nodiscard]] double value() const noexcept { return sum_ + c_; }

 private:
  double sum_ = 0.0;
  double c_ = 0.0;
};

/// One specification's result on one value.
struct SpecOutcome {
  SpecResult result = SpecResult::no_value;
  std::optional<double> margin;  // undefined: nullopt (shown as `—`)
  std::string reason;            // the measurement's no-value reason
};

/// "Specifications": `limit` on `value` (verdict.hpp's limit table).
[[nodiscard]] SpecOutcome evaluate_spec(const Limit& limit, const MeasValue& value);

/// `pass`, `fail` or `no value`.
[[nodiscard]] std::string_view spec_result_name(SpecResult r) noexcept;

/// The point verdict: pass when every applicable specification passes.
[[nodiscard]] bool point_passes(const std::vector<SpecOutcome>& outcomes) noexcept;

struct Descriptive {
  std::size_t n = 0;         // points with a value
  std::size_t excluded = 0;  // points without one
  std::optional<double> mean;
  std::optional<double> stddev;  // n >= 2
  std::optional<double> min;
  std::optional<double> max;
  std::optional<double> p25;
  std::optional<double> median;
  std::optional<double> p75;
};

/// The statistics of `values` in point-index order (nullopt = no value).
[[nodiscard]] Descriptive describe(const std::vector<std::optional<double>>& values);

/// P_q of ascending `sorted` (q in [0, 1]); nullopt when empty.
[[nodiscard]] std::optional<double> percentile(const std::vector<double>& sorted, double q);

struct YieldInterval {
  std::optional<double> yield;  // undefined when m = 0
  std::optional<double> lo;
  std::optional<double> hi;
};

/// `k` passes of `m` counted points with the 95 % Wilson score interval.
[[nodiscard]] YieldInterval wilson_yield(std::size_t k, std::size_t m);

struct Capability {
  std::optional<double> lsl;
  std::optional<double> usl;
  std::optional<double> cp;
  std::optional<double> cpk;
  bool non_normal = false;  // |skewness| > 1 or |excess kurtosis| > 2: note `assumes a normal distribution`
};

/// "Process capability" of `values` against `limit` (n >= 2).
[[nodiscard]] Capability capability(const std::vector<std::optional<double>>& values, const Limit& limit);

struct Histogram {
  double min = 0.0;
  double width = 0.0;              // 0 when every value is equal (one bin)
  std::vector<std::size_t> counts;  // one per bin
};

/// Sturges' bin count ⌈log2(n) + 1⌉ for n >= 1.
[[nodiscard]] std::size_t sturges_bins(std::size_t n) noexcept;

/// The histogram of the values with `bins` bins (0: Sturges); bins above
/// kMaxHistogramBins are refused (SIM-MEAS-006). Empty input: no bins.
[[nodiscard]] diag::Outcome<Histogram> histogram(const std::vector<std::optional<double>>& values,
                                                 std::size_t bins = 0);
/// The same with edges shared by several groups (their union's min, max).
[[nodiscard]] diag::Outcome<std::vector<Histogram>> overlaid_histograms(
    const std::vector<std::vector<std::optional<double>>>& groups, std::size_t bins = 0);

/// Pearson's r over the pairs where both have a value; undefined with
/// fewer than 3 pairs or a constant column.
[[nodiscard]] std::optional<double> pearson(const std::vector<std::optional<double>>& x,
                                            const std::vector<std::optional<double>>& y);
/// Spearman's rho: Pearson's r of the ranks (ties get their average rank).
[[nodiscard]] std::optional<double> spearman(const std::vector<std::optional<double>>& x,
                                             const std::vector<std::optional<double>>& y);

/// `%.17g`, `inf` and `-inf` ("Result export").
[[nodiscard]] std::string format_g17(double value);

}  // namespace hefesto::sim
