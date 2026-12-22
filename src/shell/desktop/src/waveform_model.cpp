// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The waveform viewer's model (hefesto/shell/waveform_model.hpp).
//
// Owner: SHELL (M9 R10, task 17.2).

#include "hefesto/shell/waveform_model.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <utility>

#include "hefesto/sim/result/raw.hpp"

namespace hefesto::shell {

namespace {

std::string lower(std::string_view text) {
  std::string out{text};
  for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return out;
}

double phase_degrees(double re, double im) {
  const double deg = std::atan2(im, re) * 180.0 / std::numbers::pi;
  return deg <= -180.0 ? deg + 360.0 : deg;  // (-180, 180]
}

// Unwraps a phase in degrees: steps of more than 180 between samples are
// taken as wraps.
void unwrap_degrees(std::vector<double>& phase) {
  double offset = 0.0;
  for (std::size_t i = 1; i < phase.size(); ++i) {
    const double raw = phase[i] + offset;
    const double step = raw - phase[i - 1];
    if (step > 180.0) offset -= 360.0;
    if (step < -180.0) offset += 360.0;
    phase[i] += offset;
  }
}

double complex_value(double re, double im, ComplexMode mode) {
  switch (mode) {
    case ComplexMode::mag:
      return std::hypot(re, im);
    case ComplexMode::db:
      return 20.0 * std::log10(std::hypot(re, im));
    case ComplexMode::phase:
      return phase_degrees(re, im);
    case ComplexMode::re:
      return re;
    case ComplexMode::im:
      break;
  }
  return im;
}

std::optional<std::size_t> find_vector(const std::vector<sim::Vector>& vectors, std::string_view name) {
  const std::string wanted = lower(name);
  for (std::size_t i = 0; i < vectors.size(); ++i) {
    if (lower(vectors[i].name) == wanted || lower(sim::display_name(vectors[i])) == wanted) return i;
  }
  return std::nullopt;
}

struct Prefix {
  int exponent;
  const char* symbol;
};

constexpr std::array<Prefix, 9> kPrefixes{{{-15, "f"},
                                           {-12, "p"},
                                           {-9, "n"},
                                           {-6, "µ"},
                                           {-3, "m"},
                                           {0, ""},
                                           {3, "k"},
                                           {6, "M"},
                                           {9, "G"}}};

// The prefix of `magnitude`: the largest whose power is <= it, from f to T.
Prefix prefix_of(double magnitude) {
  if (magnitude >= 1e12) return Prefix{12, "T"};
  Prefix chosen = kPrefixes.front();
  for (const Prefix& p : kPrefixes) {
    if (magnitude >= std::pow(10.0, p.exponent) * (1.0 - 1e-12)) chosen = p;
  }
  return chosen;
}

void fill_trace_values(WaveformTrace& trace, const sim::Vector& scale, const sim::Vector& v) {
  trace.x = scale.real;
  trace.re = v.real;
  trace.im = v.complex ? v.imag : std::vector<double>{};
}

}  // namespace

std::string_view complex_mode_name(ComplexMode mode) noexcept {
  switch (mode) {
    case ComplexMode::db:
      return "db";
    case ComplexMode::mag:
      return "mag";
    case ComplexMode::phase:
      return "phase";
    case ComplexMode::re:
      return "re";
    case ComplexMode::im:
      break;
  }
  return "im";
}

std::optional<ComplexMode> complex_mode_from(std::string_view name) noexcept {
  for (const ComplexMode m : {ComplexMode::db, ComplexMode::mag, ComplexMode::phase, ComplexMode::re, ComplexMode::im}) {
    if (complex_mode_name(m) == name) return m;
  }
  return std::nullopt;
}

std::string_view unit_of(std::string_view vector_type) noexcept {
  if (vector_type == "time") return "s";
  if (vector_type == "frequency") return "Hz";
  if (vector_type == "voltage") return "V";
  if (vector_type == "current") return "A";
  return {};
}

std::string si_label(double value, std::string_view unit) {
  std::string text = "0";
  if (value != 0.0 && std::isfinite(value)) {
    const Prefix p = prefix_of(std::fabs(value));
    std::array<char, 32> buffer{};
    (void)std::snprintf(buffer.data(), buffer.size(), "%.4g", value / std::pow(10.0, p.exponent));
    text = std::string{buffer.data()} + p.symbol;
  } else if (!std::isfinite(value)) {
    text = std::isnan(value) ? "nan" : (value > 0 ? "inf" : "-inf");
  }
  if (!unit.empty()) text += ' ' + std::string{unit};
  return text;
}

std::vector<double> displayed(const WaveformTrace& trace) {
  if (!trace.complex()) return trace.re;
  std::vector<double> out(trace.re.size());
  for (std::size_t i = 0; i < out.size(); ++i) {
    out[i] = complex_value(trace.re[i], i < trace.im.size() ? trace.im[i] : 0.0, trace.mode);
  }
  if (trace.mode == ComplexMode::phase && trace.unwrap) unwrap_degrees(out);
  return out;
}

std::optional<double> interpolate(const std::vector<double>& x, const std::vector<double>& y, double at) {
  const std::size_t n = std::min(x.size(), y.size());
  if (n == 0 || at < x.front() || at > x[n - 1]) return std::nullopt;
  const auto it = std::lower_bound(x.begin(), x.begin() + static_cast<std::ptrdiff_t>(n), at);
  const auto i = static_cast<std::size_t>(it - x.begin());
  if (x[i] == at || i == 0) return y[i];
  const double t = (at - x[i - 1]) / (x[i] - x[i - 1]);
  return y[i - 1] + t * (y[i] - y[i - 1]);
}

TraceDrawing decimate(const std::vector<double>& x, const std::vector<double>& y, double x0, double x1,
                      std::size_t columns) {
  TraceDrawing out;
  const std::size_t n = std::min(x.size(), y.size());
  if (n == 0 || columns == 0 || !(x1 > x0)) return out;
  const auto first = static_cast<std::size_t>(std::lower_bound(x.begin(), x.begin() + static_cast<std::ptrdiff_t>(n), x0) -
                                              x.begin());
  const auto last = static_cast<std::size_t>(std::upper_bound(x.begin(), x.begin() + static_cast<std::ptrdiff_t>(n), x1) -
                                             x.begin());
  if (last - first <= columns) {
    for (std::size_t i = first; i < last; ++i) out.points.emplace_back(x[i], y[i]);
    return out;
  }
  out.decimated = true;
  const double scale = static_cast<double>(columns) / (x1 - x0);
  for (std::size_t i = first; i < last; ++i) {
    const auto column = std::min(columns - 1, static_cast<std::size_t>((x[i] - x0) * scale));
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

std::string CursorReadout::delta_text() const {
  return delta_x ? "ΔX = " + si_label(*delta_x, x_unit) : std::string{};
}

std::string CursorReadout::inverse_text() const {
  return inverse ? "1/ΔX = " + si_label(*inverse, "Hz") : std::string{};
}

WaveformViewer::Added WaveformViewer::add(const std::string& job, const std::string& corner,
                                          const std::vector<sim::Vector>& vectors, std::string_view vector) {
  const std::optional<std::size_t> index = vectors.empty() ? std::nullopt : find_vector(vectors, vector);
  if (!index) return Added{std::nullopt, "No vector " + std::string{vector} + " in job " + job};
  const sim::Vector& scale = vectors.front();
  if (!scale_type_.empty() && scale.type != scale_type_) {
    return Added{std::nullopt, "Cannot mix " + scale_type_ + " and " + scale.type + " scales in one viewer"};
  }
  const sim::Vector& v = vectors[*index];
  WaveformTrace trace;
  trace.job = job;
  trace.corner = corner;
  trace.vector = v.name;
  trace.display = sim::display_name(v);
  trace.scale_type = scale.type;
  trace.type = v.type;
  trace.plot = plot_name_of(vectors);
  fill_trace_values(trace, scale, v);
  const bool first = traces_.empty();
  scale_type_ = scale.type;
  const auto same = std::find_if(traces_.begin(), traces_.end(),
                                 [&](const WaveformTrace& t) { return t.job == job && t.vector == v.name; });
  std::size_t at = traces_.size();
  if (same != traces_.end()) {
    at = static_cast<std::size_t>(same - traces_.begin());
    trace.panel = same->panel;
    trace.mode = same->mode;
    trace.unwrap = same->unwrap;
    *same = std::move(trace);
  } else {
    traces_.push_back(std::move(trace));
  }
  if (first) fit();
  return Added{at, {}};
}

void WaveformViewer::remove(std::size_t index) {
  if (index >= traces_.size()) return;
  traces_.erase(traces_.begin() + static_cast<std::ptrdiff_t>(index));
  if (selected_ && *selected_ >= traces_.size()) selected_.reset();
  if (traces_.empty()) scale_type_.clear();
}

void WaveformViewer::clear() {
  traces_.clear();
  panels_ = 1;
  y_log_ = false;
  scale_type_.clear();
  selected_.reset();
  cursor_a_.reset();
  cursor_b_.reset();
}

bool WaveformViewer::several_jobs() const {
  return std::any_of(traces_.begin(), traces_.end(),
                     [&](const WaveformTrace& t) { return t.job != traces_.front().job; });
}

std::string WaveformViewer::legend(std::size_t index) const {
  if (index >= traces_.size()) return {};
  const WaveformTrace& t = traces_[index];
  if (t.missing) return "missing: " + t.vector + " [" + t.job + "]";
  std::string text = t.display;
  if (several_jobs()) text += " [" + (t.corner.empty() ? t.job : t.corner) + "]";
  if (t.complex()) text += " (" + std::string{complex_mode_name(t.mode)} + ")";
  return text;
}

bool WaveformViewer::add_panel(std::size_t at) {
  if (at > panels_) return false;
  for (WaveformTrace& t : traces_) {
    if (t.panel >= at) ++t.panel;
  }
  ++panels_;
  return true;
}

bool WaveformViewer::remove_panel(std::size_t at) {
  if (at >= panels_ || panels_ == 1) return false;
  std::erase_if(traces_, [at](const WaveformTrace& t) { return t.panel == at; });
  for (WaveformTrace& t : traces_) {
    if (t.panel > at) --t.panel;
  }
  --panels_;
  if (selected_ && *selected_ >= traces_.size()) selected_.reset();
  if (traces_.empty()) scale_type_.clear();
  return true;
}

bool WaveformViewer::move_trace(std::size_t index, std::size_t panel) {
  if (index >= traces_.size() || panel >= panels_) return false;
  traces_[index].panel = panel;
  return true;
}

std::size_t WaveformViewer::add_missing(const std::string& job, const std::string& plot, const std::string& vector,
                                        std::size_t panel) {
  WaveformTrace trace;
  trace.job = job;
  trace.vector = vector;
  trace.display = vector;
  trace.plot = plot;
  trace.panel = std::min(panel, panels_ - 1);
  trace.missing = true;
  traces_.push_back(std::move(trace));
  return traces_.size() - 1;
}

bool WaveformViewer::set_mode(std::size_t index, ComplexMode mode, bool unwrap) {
  if (index >= traces_.size() || !traces_[index].complex()) return false;
  traces_[index].mode = mode;
  traces_[index].unwrap = unwrap;
  return true;
}

void WaveformViewer::fit() {
  bool any = false;
  XRange range;
  bool positive = true;
  for (const WaveformTrace& t : traces_) {
    if (t.x.empty()) continue;
    const auto [lo, hi] = std::minmax_element(t.x.begin(), t.x.end());
    range.lo = any ? std::min(range.lo, *lo) : *lo;
    range.hi = any ? std::max(range.hi, *hi) : *hi;
    positive = positive && *lo > 0.0;
    any = true;
  }
  if (!any) return;
  if (range.hi <= range.lo) range.hi = range.lo + 1.0;
  range.log = scale_type_ == "frequency" && positive;
  range_ = range;
}

void WaveformViewer::zoom(double center, double factor) {
  if (!(factor > 0.0)) return;
  range_.lo = center - (center - range_.lo) / factor;
  range_.hi = center + (range_.hi - center) / factor;
}

CursorReadout WaveformViewer::readout() const {
  CursorReadout out;
  out.a = cursor_a_;
  out.b = cursor_b_;
  out.x_unit = std::string{unit_of(scale_type_)};
  if (cursor_a_ && cursor_b_) {
    out.delta_x = *cursor_b_ - *cursor_a_;
    if (out.x_unit == "s" && *out.delta_x != 0.0) out.inverse = 1.0 / std::fabs(*out.delta_x);
  }
  for (std::size_t i = 0; i < traces_.size(); ++i) {
    const std::vector<double> y = displayed(traces_[i]);
    TraceReadout row{legend(i), std::nullopt, std::nullopt, std::nullopt};
    if (cursor_a_) row.at_a = interpolate(traces_[i].x, y, *cursor_a_);
    if (cursor_b_) row.at_b = interpolate(traces_[i].x, y, *cursor_b_);
    if (row.at_a && row.at_b) row.delta = *row.at_b - *row.at_a;
    out.traces.push_back(std::move(row));
  }
  return out;
}

void WaveformViewer::select(std::optional<std::size_t> index) {
  selected_ = index && *index < traces_.size() ? index : std::nullopt;
}

std::size_t WaveformViewer::update_job(const std::string& job, const std::vector<sim::Vector>& vectors, bool final) {
  if (vectors.empty()) return 0;
  std::size_t updated = 0;
  for (WaveformTrace& t : traces_) {
    if (t.job != job) continue;
    const std::optional<std::size_t> index = find_vector(vectors, t.vector);
    if (!index) continue;
    fill_trace_values(t, vectors.front(), vectors[*index]);
    t.live = !final;
    ++updated;
  }
  return updated;
}

// The rule of `sim` (sim/cmd/job_cmds.cpp plot_name): by the scale's name.
std::string plot_name_of(const std::vector<sim::Vector>& vectors) {
  if (vectors.empty()) return {};
  const std::string scale = lower(vectors.front().name);
  if (scale == "time") return "tran1";
  if (scale == "frequency") {
    return vectors.size() > 1 && lower(vectors[1].name).starts_with("onoise") ? "noise1" : "ac1";
  }
  return vectors.front().real.size() <= 1 ? "op1" : "dc1";
}

void LiveTraces::add(std::string_view vector, double value) {
  auto it = index_.find(vector);
  if (it == index_.end()) {
    it = index_.emplace(std::string{vector}, vectors_.size()).first;
    vectors_.push_back(sim::Vector{std::string{vector}, vectors_.empty() ? "time" : "", false, {}, {}});
  }
  std::vector<double>& values = vectors_[it->second].real;
  if (values.size() >= kMaxLivePoints) {
    ++dropped_;
    return;
  }
  values.push_back(value);
  fresh_ = true;
}

bool LiveTraces::due(const sim::LivePoints& live, Clock::time_point now) {
  if ((serial_ && *serial_ == live.serial) || (last_ && now - *last_ < kLivePeriod)) return false;
  serial_ = live.serial;
  last_ = now;
  return true;
}

void LiveTraces::reset() {
  serial_.reset();
  vectors_.clear();
  index_.clear();
  last_.reset();
  fresh_ = false;
  dropped_ = 0;
}

std::optional<std::vector<sim::Vector>> LiveTraces::take(Clock::time_point now) {
  if (!fresh_ || (last_ && now - *last_ < kLivePeriod)) return std::nullopt;
  last_ = now;
  fresh_ = false;
  return vectors_;
}

}  // namespace hefesto::shell
