// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Specifications, descriptive statistics, yield, capability, histograms and
// correlation, in binary64 with sums in point-index order. Owner: SIMMEAS
// (M9 R10, task 15.4). See stats.hpp.

#include "hefesto/sim/meas/stats.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
#include <numeric>

namespace hefesto::sim {

namespace {

constexpr double kWilsonZ = 1.959963984540054;

std::vector<double> present(const std::vector<std::optional<double>>& values) {
  std::vector<double> out;
  out.reserve(values.size());
  for (const auto& v : values) {
    if (v) {
      out.push_back(*v);
    }
  }
  return out;
}

double mean_of(const std::vector<double>& x) {
  CompensatedSum s;
  for (const double v : x) {
    s.add(v);
  }
  return s.value() / static_cast<double>(x.size());
}

// Σ (x_i − m)^k in index order.
double central_sum(const std::vector<double>& x, double m, int k) {
  CompensatedSum s;
  for (const double v : x) {
    s.add(std::pow(v - m, k));
  }
  return s.value();
}

double sample_stddev(const std::vector<double>& x, double m) {
  return std::sqrt(central_sum(x, m, 2) / static_cast<double>(x.size() - 1));
}

bool non_normal(const std::vector<double>& x, double m) {
  const double n = static_cast<double>(x.size());
  const double m2 = central_sum(x, m, 2) / n;
  if (m2 == 0.0) {
    return false;
  }
  const double g1 = (central_sum(x, m, 3) / n) / std::pow(m2, 1.5);
  const double g2 = (central_sum(x, m, 4) / n) / (m2 * m2) - 3.0;
  return std::fabs(g1) > 1.0 || std::fabs(g2) > 2.0;
}

void spec_limits(const Limit& limit, Capability& c) {
  switch (limit.kind) {
    case Limit::Kind::min: c.lsl = limit.a; break;
    case Limit::Kind::max: c.usl = limit.a; break;
    case Limit::Kind::range:
      c.lsl = limit.a;
      c.usl = limit.b;
      break;
    case Limit::Kind::target:
      c.lsl = limit.a - limit.b;
      c.usl = limit.a + limit.b;
      break;
  }
}

std::vector<double> ranks(const std::vector<double>& x) {
  std::vector<std::size_t> order(x.size());
  std::iota(order.begin(), order.end(), std::size_t{0});
  std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return x[a] < x[b]; });
  std::vector<double> r(x.size());
  for (std::size_t i = 0; i < order.size();) {
    std::size_t j = i;
    while (j + 1 < order.size() && x[order[j + 1]] == x[order[i]]) {
      ++j;
    }
    const double average = (static_cast<double>(i) + static_cast<double>(j)) / 2.0 + 1.0;
    for (std::size_t k = i; k <= j; ++k) {
      r[order[k]] = average;
    }
    i = j + 1;
  }
  return r;
}

std::optional<double> pearson_of(const std::vector<double>& x, const std::vector<double>& y) {
  if (x.size() < 3) {
    return std::nullopt;
  }
  const double mx = mean_of(x);
  const double my = mean_of(y);
  CompensatedSum sxy;
  CompensatedSum sxx;
  CompensatedSum syy;
  for (std::size_t i = 0; i < x.size(); ++i) {
    sxy.add((x[i] - mx) * (y[i] - my));
    sxx.add((x[i] - mx) * (x[i] - mx));
    syy.add((y[i] - my) * (y[i] - my));
  }
  if (sxx.value() == 0.0 || syy.value() == 0.0) {
    return std::nullopt;
  }
  return sxy.value() / std::sqrt(sxx.value() * syy.value());
}

void pairs(const std::vector<std::optional<double>>& x, const std::vector<std::optional<double>>& y,
           std::vector<double>& px, std::vector<double>& py) {
  for (std::size_t i = 0; i < std::min(x.size(), y.size()); ++i) {
    if (x[i] && y[i]) {
      px.push_back(*x[i]);
      py.push_back(*y[i]);
    }
  }
}

Histogram bin_values(const std::vector<double>& x, double lo, double hi, std::size_t k) {
  Histogram h;
  h.min = lo;
  if (hi == lo) {
    h.counts = {x.size()};
    return h;
  }
  h.width = (hi - lo) / static_cast<double>(k);
  h.counts.assign(k, 0);
  for (const double v : x) {
    const double j = std::floor((v - lo) / h.width);
    const std::size_t bin = j < 0.0 ? 0 : std::min(k - 1, static_cast<std::size_t>(j));
    ++h.counts[bin];
  }
  return h;
}

diag::Status check_bins(std::size_t bins) {
  if (bins > kMaxHistogramBins) {
    return diag::make("SIM-MEAS-006", "histogram bins must be 1 to " + std::to_string(kMaxHistogramBins));
  }
  return diag::Done{};
}

}  // namespace

void CompensatedSum::add(double x) noexcept {
  const double t = sum_ + x;
  c_ += std::fabs(sum_) >= std::fabs(x) ? (sum_ - t) + x : (x - t) + sum_;
  sum_ = t;
}

SpecOutcome evaluate_spec(const Limit& limit, const MeasValue& value) {
  SpecOutcome out;
  out.result = check_limit(limit, value.value);
  out.margin = margin(limit, value.value);
  out.reason = value.value ? std::string{} : value.reason;
  return out;
}

std::string_view spec_result_name(SpecResult r) noexcept {
  switch (r) {
    case SpecResult::pass: return "pass";
    case SpecResult::fail: return "fail";
    default: return "no value";
  }
}

bool point_passes(const std::vector<SpecOutcome>& outcomes) noexcept {
  return std::all_of(outcomes.begin(), outcomes.end(), [](const SpecOutcome& o) { return o.result == SpecResult::pass; });
}

std::optional<double> percentile(const std::vector<double>& sorted, double q) {
  if (sorted.empty()) {
    return std::nullopt;
  }
  const double h = static_cast<double>(sorted.size() - 1) * q + 1.0;
  const double fl = std::floor(h);
  const auto i = static_cast<std::size_t>(fl);  // 1-based
  if (i >= sorted.size()) {
    return sorted.back();
  }
  return sorted[i - 1] + (h - fl) * (sorted[i] - sorted[i - 1]);
}

Descriptive describe(const std::vector<std::optional<double>>& values) {
  Descriptive d;
  const std::vector<double> x = present(values);
  d.n = x.size();
  d.excluded = values.size() - x.size();
  if (x.empty()) {
    return d;
  }
  const double m = mean_of(x);
  d.mean = m;
  if (x.size() >= 2) {
    d.stddev = sample_stddev(x, m);
  }
  std::vector<double> sorted = x;
  std::sort(sorted.begin(), sorted.end());
  d.min = sorted.front();
  d.max = sorted.back();
  d.p25 = percentile(sorted, 0.25);
  d.median = percentile(sorted, 0.5);
  d.p75 = percentile(sorted, 0.75);
  return d;
}

YieldInterval wilson_yield(std::size_t k, std::size_t m) {
  YieldInterval out;
  if (m == 0) {
    return out;
  }
  const double md = static_cast<double>(m);
  const double y = static_cast<double>(k) / md;
  const double z2 = kWilsonZ * kWilsonZ;
  const double c = (y + z2 / (2.0 * md)) / (1.0 + z2 / md);
  const double h = kWilsonZ * std::sqrt(y * (1.0 - y) / md + z2 / (4.0 * md * md)) / (1.0 + z2 / md);
  out.yield = y;
  out.lo = std::max(0.0, c - h);
  out.hi = std::min(1.0, c + h);
  return out;
}

Capability capability(const std::vector<std::optional<double>>& values, const Limit& limit) {
  Capability c;
  spec_limits(limit, c);
  const std::vector<double> x = present(values);
  if (x.size() < 2) {
    return c;
  }
  const double m = mean_of(x);
  const double s = sample_stddev(x, m);
  c.non_normal = non_normal(x, m);
  if (s == 0.0) {
    const bool all_pass = std::all_of(x.begin(), x.end(), [&](double v) { return check_limit(limit, v) == SpecResult::pass; });
    const double inf = all_pass ? std::numeric_limits<double>::infinity() : -std::numeric_limits<double>::infinity();
    c.cpk = inf;
    if (c.lsl && c.usl) {
      c.cp = inf;
    }
    return c;
  }
  if (c.lsl && c.usl) {
    c.cp = (*c.usl - *c.lsl) / (6.0 * s);
    c.cpk = std::min(*c.usl - m, m - *c.lsl) / (3.0 * s);
  } else if (c.lsl) {
    c.cpk = (m - *c.lsl) / (3.0 * s);
  } else if (c.usl) {
    c.cpk = (*c.usl - m) / (3.0 * s);
  }
  return c;
}

std::size_t sturges_bins(std::size_t n) noexcept {
  return n == 0 ? 1 : static_cast<std::size_t>(std::ceil(std::log2(static_cast<double>(n)) + 1.0));
}

diag::Outcome<Histogram> histogram(const std::vector<std::optional<double>>& values, std::size_t bins) {
  auto all = overlaid_histograms({values}, bins);
  if (!all.ok()) {
    return all.error();
  }
  return std::move(all.value().front());
}

diag::Outcome<std::vector<Histogram>> overlaid_histograms(const std::vector<std::vector<std::optional<double>>>& groups,
                                                          std::size_t bins) {
  if (auto s = check_bins(bins); !s.ok()) {
    return s.error();
  }
  std::vector<double> all;
  for (const auto& g : groups) {
    const auto x = present(g);
    all.insert(all.end(), x.begin(), x.end());
  }
  std::vector<Histogram> out;
  if (all.empty()) {
    out.resize(groups.size());
    return out;
  }
  const auto [lo, hi] = std::minmax_element(all.begin(), all.end());
  const std::size_t k = bins == 0 ? sturges_bins(all.size()) : bins;
  for (const auto& g : groups) {
    out.push_back(bin_values(present(g), *lo, *hi, k));
  }
  return out;
}

std::optional<double> pearson(const std::vector<std::optional<double>>& x, const std::vector<std::optional<double>>& y) {
  std::vector<double> px;
  std::vector<double> py;
  pairs(x, y, px, py);
  return pearson_of(px, py);
}

std::optional<double> spearman(const std::vector<std::optional<double>>& x,
                               const std::vector<std::optional<double>>& y) {
  std::vector<double> px;
  std::vector<double> py;
  pairs(x, y, px, py);
  if (px.size() < 3) {
    return std::nullopt;
  }
  return pearson_of(ranks(px), ranks(py));
}

std::string format_g17(double value) {
  if (std::isinf(value)) {
    return value > 0 ? "inf" : "-inf";
  }
  std::array<char, 40> buf{};
  std::snprintf(buf.data(), buf.size(), "%.17g", value);
  return buf.data();
}

}  // namespace hefesto::sim
