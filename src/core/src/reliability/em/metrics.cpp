// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// EM items and current metrics (capability reliability-em-check, "Check
// scope and items", "Current metrics"; design D9).
//
// Owner: EM.

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <vector>

#include "hefesto/reliability/codes.hpp"
#include "hefesto/reliability/em/em.hpp"
#include "hefesto/reliability/store/format.hpp"
#include "hefesto/reliability/store/store.hpp"
#include "hefesto/tech/technology.hpp"

namespace hefesto::reliability {

namespace {

/// The samples inside [t0, tn] with interpolated end samples.
struct Samples {
  std::vector<double> t;
  std::vector<double> i;
};

Samples window_samples(const Waveform& w, double t0, double tn) {
  Samples s;
  s.t.push_back(t0);
  s.i.push_back(w.at(t0));
  for (std::size_t k = 0; k < w.t.size(); ++k) {
    if (w.t[k] > t0 && w.t[k] < tn) {
      s.t.push_back(w.t[k]);
      s.i.push_back(w.i[k]);
    }
  }
  if (tn > t0) {
    s.t.push_back(tn);
    s.i.push_back(w.at(tn));
  }
  return s;
}

double absolute_area(double h, double a, double b) {
  if (a * b >= 0.0) {
    return h * (std::abs(a) + std::abs(b)) / 2.0;
  }
  return h * (a * a + b * b) / (2.0 * (std::abs(a) + std::abs(b)));
}

double directed_area(double h, double a, double b) {
  if (a >= 0.0 && b >= 0.0) {
    return h * (a + b) / 2.0;
  }
  if (a <= 0.0 && b <= 0.0) {
    return 0.0;
  }
  const double p = std::max(a, b);
  return h * p * p / (2.0 * (std::abs(a) + std::abs(b)));
}

Direction direction_of(const std::vector<double>& i, double peak) {
  bool positive = false;
  bool negative = false;
  for (const double v : i) {
    if (std::abs(v) > 1e-3 * peak) {
      positive = positive || v > 0.0;
      negative = negative || v < 0.0;
    }
  }
  return positive && negative ? Direction::bi : Direction::uni;
}

Metrics constant_metrics(double value_a) {
  const double m = std::abs(value_a) * 1000.0;
  return Metrics{m, m, m, m, m, Direction::uni};
}

}  // namespace

double Metrics::value(Metric metric) const noexcept {
  switch (metric) {
    case Metric::avg:
      return avg;
    case Metric::absavg:
      return absavg;
    case Metric::rms:
      return rms;
    case Metric::peak:
      return peak;
    case Metric::peakdir:
      return peakdir;
  }
  return avg;
}

bool is_fill_type(const tech::Technology& technology, tech::TileType type) {
  std::string name{technology.type_name(type)};
  std::transform(name.begin(), name.end(), name.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return name.find("fill") != std::string::npos;
}

std::vector<EmItem> build_items(const AnalysisNetwork& network, const tech::Technology& technology) {
  std::vector<EmItem> out;
  const std::vector<std::size_t> order = canonical_resistors(network);
  for (std::size_t k = 0; k < order.size(); ++k) {
    const AnalysisResistor& r = network.resistors[order[k]];
    if (is_fill_type(technology, r.type)) {
      continue;
    }
    EmItem item;
    item.index = k;
    item.resistor = order[k];
    item.net = network.net;
    item.type = r.type;
    item.cut = r.cut;
    item.rect = r.rect;
    item.a = r.a;
    item.b = r.b;
    if (r.cut) {
      item.cuts = std::max(1, r.cuts_x * r.cuts_y);
      item.no_resistance = !(r.ohms > 0.0);
    } else {
      item.width_um = r.width_um;
      const double area = r.rect ? (r.rect->x2 - r.rect->x1) * (r.rect->y2 - r.rect->y1) : 0.0;
      item.length_um = r.width_um > 0.0 ? area / r.width_um : 0.0;
    }
    out.push_back(item);
  }
  return out;
}

diag::Outcome<Metrics> compute_metrics(const Waveform& current_a, std::optional<double> t0, std::optional<double> tn) {
  if (current_a.constant() || current_a.t.size() == 1) {
    return constant_metrics(current_a.i.empty() ? 0.0 : current_a.i.front());
  }
  const double lo = t0.value_or(current_a.t.front());
  const double hi = tn.value_or(current_a.t.back());
  const Samples s = window_samples(current_a, lo, hi);
  const double total = hi - lo;
  if (!(total > 0.0)) {
    return diag::make_native(codes::kEmZeroWindow, "the EM window [" + format_e6(lo) + ", " + format_e6(hi) +
                                                       "] s has zero length but more than one sample");
  }
  double peak = 0.0;
  for (const double v : s.i) {
    peak = std::max(peak, std::abs(v));
  }
  const auto first_peak = std::find_if(s.i.begin(), s.i.end(), [&](double v) { return std::abs(v) == peak; });
  const double sign = first_peak != s.i.end() && *first_peak < 0.0 ? -1.0 : 1.0;
  double signed_area = 0.0;
  double abs_area = 0.0;
  double square = 0.0;
  double directed = 0.0;
  for (std::size_t k = 0; k + 1 < s.t.size(); ++k) {
    const double h = s.t[k + 1] - s.t[k];
    const double a = s.i[k];
    const double b = s.i[k + 1];
    signed_area += h * (a + b) / 2.0;
    abs_area += absolute_area(h, a, b);
    square += h * (a * a + a * b + b * b) / 3.0;
    directed += directed_area(h, sign * a, sign * b);
  }
  Metrics m;
  m.avg = std::abs(signed_area) / total * 1000.0;
  m.absavg = abs_area / total * 1000.0;
  m.rms = std::sqrt(square / total) * 1000.0;
  m.peak = peak * 1000.0;
  m.peakdir = directed / total * 1000.0;
  m.direction = direction_of(s.i, peak);
  return m;
}

std::vector<double> derivative(const std::vector<double>& t, const std::vector<double>& v) {
  const std::size_t n = std::min(t.size(), v.size());
  std::vector<double> out(n, 0.0);
  for (std::size_t k = 0; k < n && n > 1; ++k) {
    const std::size_t lo = k == 0 ? 0 : k - 1;
    const std::size_t hi = k + 1 == n ? k : k + 1;
    const double dt = t[hi] - t[lo];
    out[k] = dt > 0.0 ? (v[hi] - v[lo]) / dt : 0.0;
  }
  return out;
}

std::vector<Waveform> branch_currents(const AnalysisNetwork& network, const std::vector<double>& times,
                                      const std::vector<std::vector<double>>& node_volts) {
  std::vector<Waveform> out(network.resistors.size());
  for (std::size_t k = 0; k < network.resistors.size(); ++k) {
    const AnalysisResistor& r = network.resistors[k];
    if (times.size() > 1) {
      out[k].t = times;
    }
    const std::size_t samples = std::max<std::size_t>(times.size(), 1);
    for (std::size_t s = 0; s < samples; ++s) {
      const double va = r.a < node_volts.size() && s < node_volts[r.a].size() ? node_volts[r.a][s] : 0.0;
      const double vb = r.b < node_volts.size() && s < node_volts[r.b].size() ? node_volts[r.b][s] : 0.0;
      out[k].i.push_back(r.ohms > 0.0 ? (va - vb) / r.ohms : std::nan(""));
    }
  }
  return out;
}

}  // namespace hefesto::reliability
