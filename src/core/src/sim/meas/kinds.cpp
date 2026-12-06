// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// "Measurement definitions": the kinds on a piecewise-linear y(x), with an
// optional window, and the AC kinds on complex vectors (dB and unwrapped
// phase, interpolated linearly in log10 f for a logarithmic sweep and in f
// for a linear one). The crossing rule is that of simulation-analyses-and-
// results "Waveform measurements": a sample equal to the level counts once,
// in the direction of the next differing sample.
//
// Owner: SIMMEAS (M9 R10, task 15.4).

#include <algorithm>
#include <cctype>
#include <cmath>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/sim/deck/spice_text.hpp"
#include "hefesto/sim/meas/meas.hpp"
#include "hefesto/sim/result/raw.hpp"

namespace hefesto::sim {

namespace {

using Samples = std::vector<double>;

struct Wave {
  Samples x;
  Samples y;
};

MeasValue none(std::string reason) {
  return MeasValue{std::nullopt, std::move(reason)};
}

MeasValue value(double v) {
  if (!std::isfinite(v)) {
    return none("non-finite result");
  }
  return MeasValue{v, {}};
}

std::string plot_kind(const std::string& plot_name) {
  std::string kind;
  for (const char c : plot_name) {
    if (std::isalpha(static_cast<unsigned char>(c)) == 0) {
      break;
    }
    kind.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
  }
  return kind;
}

const Plot* find_plot(const Plots& plots, const Measurement& m) {
  std::size_t seen = 0;
  for (const Plot& p : plots) {
    if (plot_kind(p.name) == m.plot && ++seen == m.occurrence) {
      return &p;
    }
  }
  return nullptr;
}

// `v(x)` also finds the vector named `x`; names compare case-insensitively.
const Vector* find_vector(const Plot& plot, const std::string& name) {
  const std::string want = ascii_lower(name);
  std::string inner;
  if (want.size() > 3 && want.starts_with("v(") && want.back() == ')') {
    inner = want.substr(2, want.size() - 3);
  }
  for (const Vector& v : plot.vectors) {
    const std::string n = ascii_lower(v.name);
    if (n == want || ascii_lower(display_name(v)) == want || (!inner.empty() && n == inner)) {
      return &v;
    }
  }
  return nullptr;
}

std::string no_vector(const std::string& name, const Measurement& m) {
  return "vector " + name + " not in plot " + m.plot;
}

double magnitude(const Vector& v, std::size_t i) {
  return v.complex && i < v.imag.size() ? std::hypot(v.real[i], v.imag[i]) : v.real[i];
}

// The plot's scale and `name` (its magnitude when complex) as y(x).
std::optional<Wave> wave_of(const Plot& plot, const std::string& name) {
  const Vector* v = find_vector(plot, name);
  if (v == nullptr || plot.vectors.empty()) {
    return std::nullopt;
  }
  const Vector& scale = plot.vectors.front();
  const std::size_t n = std::min(scale.real.size(), v->real.size());
  Wave w;
  w.x.assign(scale.real.begin(), scale.real.begin() + static_cast<std::ptrdiff_t>(n));
  w.y.reserve(n);
  for (std::size_t i = 0; i < n; ++i) {
    w.y.push_back(magnitude(*v, i));
  }
  return w;
}

double lerp(double x0, double x1, double y0, double y1, double x) {
  return x1 == x0 ? y0 : y0 + (y1 - y0) * (x - x0) / (x1 - x0);
}

bool between(double x, double a, double b) {
  return (x >= a && x <= b) || (x >= b && x <= a);
}

std::optional<double> interpolate(const Wave& w, double x0) {
  for (std::size_t i = 1; i < w.x.size(); ++i) {
    if (between(x0, w.x[i - 1], w.x[i])) {
      return lerp(w.x[i - 1], w.x[i], w.y[i - 1], w.y[i], x0);
    }
  }
  if (w.x.size() == 1 && w.x[0] == x0) {
    return w.y[0];
  }
  return std::nullopt;
}

// The wave restricted to [a, b] (ascending x), with the interpolated end
// points; the whole wave without a window.
std::optional<Wave> window(const Wave& w, const Measurement& m) {
  if (w.x.empty()) {
    return std::nullopt;
  }
  const auto [lo_it, hi_it] = std::minmax_element(w.x.begin(), w.x.end());
  const double a = m.from.value_or(*lo_it);
  const double b = m.to.value_or(*hi_it);
  if (!m.from && !m.to) {
    return w;
  }
  if (!(b >= a) || !interpolate(w, a) || !interpolate(w, b)) {
    return std::nullopt;
  }
  Wave out;
  out.x.push_back(a);
  out.y.push_back(*interpolate(w, a));
  const bool descending = w.x.front() > w.x.back();
  for (std::size_t j = 0; j < w.x.size(); ++j) {
    const std::size_t i = descending ? w.x.size() - 1 - j : j;  // ascending x
    if (w.x[i] > a && w.x[i] < b) {
      out.x.push_back(w.x[i]);
      out.y.push_back(w.y[i]);
    }
  }
  if (b > a) {
    out.x.push_back(b);
    out.y.push_back(*interpolate(w, b));
  }
  return out;
}

struct Extreme {
  double value = 0.0;
  double at = 0.0;
};

Extreme extreme(const Wave& w, bool maximum) {
  Extreme e{w.y.front(), w.x.front()};
  for (std::size_t i = 1; i < w.y.size(); ++i) {
    if (maximum ? w.y[i] > e.value : w.y[i] < e.value) {
      e = Extreme{w.y[i], w.x[i]};
    }
  }
  return e;
}

// ∫ y dx (trapezoidal), or ∫ y² dx exactly per linear segment.
double integral(const Wave& w, bool squared) {
  double sum = 0.0;
  double c = 0.0;  // Neumaier compensation
  for (std::size_t i = 1; i < w.x.size(); ++i) {
    const double dx = w.x[i] - w.x[i - 1];
    const double y0 = w.y[i - 1];
    const double y1 = w.y[i];
    const double term = squared ? dx * (y0 * y0 + y0 * y1 + y1 * y1) / 3.0 : dx * (y0 + y1) / 2.0;
    const double t = sum + term;
    c += std::fabs(sum) >= std::fabs(term) ? (sum - t) + term : (term - t) + sum;
    sum = t;
  }
  return sum + c;
}

const char* dir_name(int dir) {
  return dir > 0 ? "rise" : (dir < 0 ? "fall" : "either");
}

int direction_after(const Samples& y, std::size_t i, double level) {
  for (std::size_t j = i; j < y.size(); ++j) {
    if (y[j] != level) {
      return y[j] > level ? 1 : -1;
    }
  }
  return 0;
}

struct Crossing {
  double at = 0.0;
  int dir = 0;
};

std::optional<Crossing> crossing_at(const Wave& w, std::size_t i, double level) {
  const Samples& x = w.x;
  const Samples& y = w.y;
  if (y[i] == level) {
    if (i > 0 && y[i - 1] == level) {
      return std::nullopt;
    }
    const int d = direction_after(y, i + 1, level);
    if (d == 0 || (i > 0 && (y[i - 1] > level) == (d > 0))) {
      return std::nullopt;
    }
    return Crossing{x[i], d};
  }
  if (i == 0 || y[i - 1] == level || (y[i - 1] < level) == (y[i] < level)) {
    return std::nullopt;
  }
  return Crossing{lerp(y[i - 1], y[i], x[i - 1], x[i], level), y[i] > y[i - 1] ? 1 : -1};
}

std::string crossing_reason(const CrossSpec& c) {
  return "no crossing of " + format_g12(c.level) + " (" + dir_name(c.dir) + ", k=" +
         (c.last ? std::string{"last"} : std::to_string(c.k)) + ")";
}

MeasValue find_crossing(const Wave& w, const CrossSpec& c) {
  std::uint32_t seen = 0;
  std::optional<double> last;
  for (std::size_t i = 0; i < w.y.size(); ++i) {
    const auto x = crossing_at(w, i, c.level);
    if (!x || (c.dir != 0 && x->dir != c.dir) || (c.td && x->at < *c.td)) {
      continue;
    }
    if (c.last) {
      last = x->at;
    } else if (++seen == c.k) {
      return value(x->at);
    }
  }
  return last ? value(*last) : none(crossing_reason(c));
}

MeasValue crossing_on(const Plot& plot, const Measurement& m, const CrossSpec& c) {
  const std::string& name = c.vector.empty() ? m.vector : c.vector;
  const auto w = wave_of(plot, name);
  return w ? find_crossing(*w, c) : none(no_vector(name, m));
}

MeasValue edge_time(const Wave& w, const Measurement& m, int dir) {
  // risetime: lo+f_lo..lo+f_hi; falltime: from the hi fraction down to the lo one.
  CrossSpec first{{}, m.lo + (dir > 0 ? m.f_lo : m.f_hi) * (m.hi - m.lo), dir, 1, false, std::nullopt};
  CrossSpec second{{}, m.lo + (dir > 0 ? m.f_hi : m.f_lo) * (m.hi - m.lo), dir, 1, false, std::nullopt};
  const MeasValue a = find_crossing(w, first);
  if (!a.value) {
    return a;
  }
  const MeasValue b = find_crossing(w, second);
  return b.value ? value(*b.value - *a.value) : b;
}

MeasValue deriv_at(const Wave& w, double x0) {
  const std::size_t n = w.x.size();
  if (n < 2) {
    return none("deriv_at needs two samples");
  }
  for (std::size_t i = 0; i + 1 < n; ++i) {
    // At a sample: the segment to its right; the last sample uses its left.
    const bool inside = between(x0, w.x[i], w.x[i + 1]) && x0 != w.x[i + 1];
    if (inside || (i + 2 == n && x0 == w.x[i + 1])) {
      const double dx = w.x[i + 1] - w.x[i];
      return dx == 0.0 ? none("zero-width segment at " + format_g12(x0)) : value((w.y[i + 1] - w.y[i]) / dx);
    }
  }
  return none(format_g12(x0) + " is outside the scale");
}

MeasValue windowed(const Wave& whole, const Measurement& m) {
  const auto w = window(whole, m);
  if (!w || w->x.empty()) {
    return none("window outside the scale");
  }
  switch (m.kind) {
    case MeasKind::min: return value(extreme(*w, false).value);
    case MeasKind::max: return value(extreme(*w, true).value);
    case MeasKind::min_at: return value(extreme(*w, false).at);
    case MeasKind::max_at: return value(extreme(*w, true).at);
    case MeasKind::pp: return value(extreme(*w, true).value - extreme(*w, false).value);
    case MeasKind::integ: return value(integral(*w, false));
    default: break;
  }
  const double span = w->x.back() - w->x.front();
  if (!(span > 0.0)) {
    return none("the window must have b > a");
  }
  const bool rms = m.kind == MeasKind::rms;
  const double mean = integral(*w, rms) / span;
  return value(rms ? std::sqrt(mean) : mean);
}

MeasValue value_at(const Plot& plot, const Wave& w, const Measurement& m) {
  double x0 = m.at.value_or(0.0);
  if (m.at_when) {
    const MeasValue when = crossing_on(plot, m, *m.at_when);
    if (!when.value) {
      return when;
    }
    x0 = *when.value;
  }
  const auto y = interpolate(w, x0);
  return y ? value(*y) : none(format_g12(x0) + " is outside the scale");
}

MeasValue delay(const Plot& plot, const Measurement& m) {
  const MeasValue t0 = crossing_on(plot, m, m.trig);
  if (!t0.value) {
    return t0;
  }
  const MeasValue t1 = crossing_on(plot, m, m.targ);
  return t1.value ? value(*t1.value - *t0.value) : t1;
}

// --- AC ---

struct AcCurve {
  Samples x;    // log10 f, or f for a linear sweep
  bool log = false;
  Samples db;
  Samples phase;  // degrees, unwrapped from the first frequency
};

// A sweep is linear when its steps are equal (relative 1e-6), else
// logarithmic when every frequency is positive (R10-SIM-3).
bool linear_sweep(const Samples& f) {
  if (f.size() < 3) {
    return true;
  }
  const double step = f[1] - f[0];
  for (std::size_t i = 2; i < f.size(); ++i) {
    if (std::fabs((f[i] - f[i - 1]) - step) > 1e-6 * std::fabs(step)) {
      return false;
    }
  }
  return true;
}

std::optional<AcCurve> ac_curve(const Plot& plot, const Vector& v) {
  const Vector& scale = plot.vectors.front();
  const std::size_t n = std::min(scale.real.size(), v.real.size());
  if (n == 0) {
    return std::nullopt;
  }
  AcCurve c;
  const Samples f(scale.real.begin(), scale.real.begin() + static_cast<std::ptrdiff_t>(n));
  c.log = !linear_sweep(f) && std::all_of(f.begin(), f.end(), [](double x) { return x > 0.0; });
  double previous = 0.0;
  for (std::size_t i = 0; i < n; ++i) {
    const double re = v.real[i];
    const double im = v.complex && i < v.imag.size() ? v.imag[i] : 0.0;
    c.x.push_back(c.log ? std::log10(f[i]) : f[i]);
    c.db.push_back(20.0 * std::log10(std::hypot(re, im)));
    double ph = std::atan2(im, re) * 180.0 / std::numbers::pi;
    if (i > 0) {
      double d = std::remainder(ph - previous, 360.0);  // into [-180, 180]
      d = d == -180.0 ? 180.0 : d;                     // (-180, 180]
      ph = previous + d;
    }
    c.phase.push_back(ph);
    previous = ph;
  }
  return c;
}

double frequency(const AcCurve& c, double x) {
  return c.log ? std::pow(10.0, x) : x;
}

// The first x where `y` crosses `level` falling.
std::optional<double> falling_cross(const Samples& x, const Samples& y, double level) {
  const Wave w{x, y};
  const MeasValue v = find_crossing(w, CrossSpec{{}, level, -1, 1, false, std::nullopt});
  return v.value;
}

MeasValue ac_kind(const Plot& plot, const Measurement& m) {
  const Vector* v = find_vector(plot, m.vector);
  if (v == nullptr) {
    return none(no_vector(m.vector, m));
  }
  const auto c = ac_curve(plot, *v);
  if (!c) {
    return none("empty plot " + m.plot);
  }
  if (m.kind == MeasKind::dcgain) {
    return value(c->db.front());
  }
  if (m.kind == MeasKind::gain_margin) {
    const auto x180 = falling_cross(c->x, c->phase, -180.0);
    if (!x180) {
      return none("no crossing of -180 (fall, k=1)");
    }
    return value(-*interpolate(Wave{c->x, c->db}, *x180));
  }
  const double level = m.kind == MeasKind::bw3db ? c->db.front() - 3.0 : 0.0;
  const auto xc = falling_cross(c->x, c->db, level);
  if (!xc) {
    return none("no crossing of " + format_g12(level) + " (fall, k=1)");
  }
  if (m.kind == MeasKind::phase_margin) {
    return value(180.0 + *interpolate(Wave{c->x, c->phase}, *xc));
  }
  return value(frequency(*c, *xc));
}

MeasValue op_value(const Plot& plot, const Measurement& m) {
  const Vector* v = find_vector(plot, m.vector);
  if (v == nullptr || v->real.empty()) {
    return none(no_vector(m.vector, m));
  }
  return value(magnitude(*v, 0));
}

bool is_ac_kind(MeasKind k) {
  return k == MeasKind::dcgain || k == MeasKind::ugbw || k == MeasKind::bw3db || k == MeasKind::phase_margin ||
         k == MeasKind::gain_margin;
}

MeasValue on_wave(const Plot& plot, const Wave& w, const Measurement& m) {
  switch (m.kind) {
    case MeasKind::value_at: return value_at(plot, w, m);
    case MeasKind::cross:
    case MeasKind::when: return find_crossing(w, m.trig);
    case MeasKind::risetime: return edge_time(w, m, 1);
    case MeasKind::falltime: return edge_time(w, m, -1);
    case MeasKind::deriv_at: return deriv_at(w, m.at.value_or(0.0));
    default: return windowed(w, m);
  }
}

}  // namespace

MeasValue measure(const Plots& plots, const Measurement& m) {
  if (m.kind == MeasKind::expression) {
    return none("an expression needs evaluate_point");
  }
  const Plot* plot = find_plot(plots, m);
  if (plot == nullptr) {
    return none("no plot " + m.plot + (m.occurrence > 1 ? "#" + std::to_string(m.occurrence) : std::string{}));
  }
  if (m.kind == MeasKind::op) {
    return op_value(*plot, m);
  }
  if (plot->vectors.empty()) {
    return none("empty plot " + m.plot);
  }
  if (is_ac_kind(m.kind)) {
    return ac_kind(*plot, m);
  }
  if (m.kind == MeasKind::delay) {
    return delay(*plot, m);
  }
  const auto w = wave_of(*plot, m.vector);
  if (!w || w->x.empty()) {
    return none(no_vector(m.vector, m));
  }
  return on_wave(*plot, *w, m);
}

}  // namespace hefesto::sim
