// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Static and dynamic IR-drop analysis (capability reliability-ir-drop,
// "Static analysis", "Dynamic analysis", "Branch currents", "Drop budget
// and violations"; design D8).
//
// Owner: IR.

#include "hefesto/reliability/ir/analysis.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <utility>

#include "hefesto/reliability/codes.hpp"
#include "hefesto/reliability/store/format.hpp"

namespace hefesto::reliability {

namespace {

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

Grid make_grid(const NetInput& in) {
  const AnalysisNetwork& n = *in.network;
  Grid g;
  g.net = n.net;
  for (const AnalysisNode& node : n.nodes) {
    g.node_names.push_back(node.name);
    g.positions.push_back(GridPoint{node.x_um, node.y_um});
  }
  for (const AnalysisResistor& r : n.resistors) {
    g.resistors.push_back(GridResistor{r.a, r.b, r.ohms});
  }
  for (std::size_t s = 0; s < in.supply.sources.size() && s < in.source_nodes.size(); ++s) {
    if (in.source_nodes[s]) {
      g.sources.push_back(GridSource{*in.source_nodes[s], in.supply.volts, in.supply.sources[s].series_ohms});
    }
  }
  g.node_cap = in.node_cap;
  return g;
}

/// The window of one waveform: the settings', else the waveform's ends.
std::pair<double, double> window_of(const Waveform& w, const AnalysisSettings& s) {
  const double first = w.t.empty() ? 0.0 : w.t.front();
  const double last = w.t.empty() ? 0.0 : w.t.back();
  return {s.t1.value_or(first), s.t2.value_or(last)};
}

/// Per node: the static loads (window averages).
std::vector<double> static_loads(const NetInput& in, const AnalysisSettings& s) {
  std::vector<double> out(in.network->nodes.size(), 0.0);
  for (std::size_t k = 0; k < in.network->loads.size() && k < in.loads.per_load.size(); ++k) {
    const auto [t1, t2] = window_of(in.loads.per_load[k], s);
    out[in.network->loads[k].node] += window_average(in.loads.per_load[k], t1, t2);
  }
  return out;
}

/// Per node: the loads at time t.
std::vector<double> loads_at(const NetInput& in, double t) {
  std::vector<double> out(in.network->nodes.size(), 0.0);
  for (std::size_t k = 0; k < in.network->loads.size() && k < in.loads.per_load.size(); ++k) {
    out[in.network->loads[k].node] += in.loads.per_load[k].at(t);
  }
  return out;
}

double drop_of(const SupplyResult& r, double v) {
  if (std::isnan(v)) {
    return kNaN;
  }
  return r.polarity == Polarity::power ? r.volts - v : v - r.volts;
}

void add_branches(const AnalysisNetwork& n, const std::vector<double>& v, SupplyResult& r) {
  r.branch.resize(n.resistors.size());
  for (std::size_t k = 0; k < n.resistors.size(); ++k) {
    const AnalysisResistor& res = n.resistors[k];
    const double i = res.ohms > 0.0 ? (v[res.a] - v[res.b]) / res.ohms : kNaN;
    r.branch[k].push_back(i);
  }
}

/// Adds the drops at one more time point to the kept series.
void keep_drops(const std::vector<double>& v, const AnalysisSettings& s, SupplyResult& r) {
  if (!s.keep_series) {
    return;
  }
  r.drop_series.resize(v.size());
  for (std::size_t n = 0; n < v.size(); ++n) {
    r.drop_series[n].push_back(drop_of(r, v[n]));
  }
}

void record_drops(const std::vector<double>& v, double t, SupplyResult& r) {
  for (std::size_t n = 0; n < v.size(); ++n) {
    const double d = drop_of(r, v[n]);
    if (std::isnan(d)) {
      continue;
    }
    if (std::isnan(r.drop[n]) || d > r.drop[n]) {
      r.drop[n] = d;
      r.drop_time[n] = t;
    }
  }
}

SupplyResult blank(const NetInput& in) {
  SupplyResult r;
  r.net = in.network->net;
  r.polarity = in.supply.polarity;
  r.volts = in.supply.volts;
  r.drop.assign(in.network->nodes.size(), kNaN);
  r.drop_time.assign(in.network->nodes.size(), kNaN);
  return r;
}

diag::Outcome<SupplyResult> solve_static_net(const NetInput& in, const AnalysisSettings& s, diag::DiagnosticSink& sink) {
  const std::vector<double> loads = static_loads(in, s);
  auto solved = solve_static(make_grid(in), loads, s.solver, sink);
  if (!solved.ok()) {
    return solved.error();
  }
  SupplyResult r = blank(in);
  r.method = solved.value().method;
  record_drops(solved.value().v, s.t1.value_or(0.0), r);
  add_branches(*in.network, solved.value().v, r);
  return r;
}

diag::Outcome<SupplyResult> solve_dynamic_net(const NetInput& in, const std::vector<double>& times,
                                              const AnalysisSettings& s, diag::DiagnosticSink& sink) {
  auto solver = TransientSolver::create(make_grid(in), s.method, s.solver, sink);
  if (!solver.ok()) {
    return solver.error();
  }
  SupplyResult r = blank(in);
  r.times = times;
  for (std::size_t k = 0; k < times.size(); ++k) {
    const diag::Status st = k == 0 ? solver.value().start(loads_at(in, times[0]))
                                   : solver.value().step(times[k] - times[k - 1], loads_at(in, times[k]));
    if (!st.ok()) {
      return st.error();
    }
    record_drops(solver.value().voltages(), times[k], r);
    keep_drops(solver.value().voltages(), s, r);
    add_branches(*in.network, solver.value().voltages(), r);
    if (s.solver.cancel.requested()) {
      return diag::make_native(codes::kCmdCancelled, "the IR-drop run was cancelled");
    }
  }
  return r;
}

/// `cosim` (no solve): the node voltages averaged over the window (static)
/// or at each time point (dynamic).
SupplyResult cosim_net(const NetInput& in, const std::vector<double>& times, const AnalysisSettings& s) {
  SupplyResult r = blank(in);
  r.solved = false;
  std::vector<double> v(in.node_volts.size());
  if (!s.dynamic) {
    for (std::size_t n = 0; n < v.size(); ++n) {
      const auto [t1, t2] = window_of(in.node_volts[n], s);
      v[n] = window_average(in.node_volts[n], t1, t2);
    }
    record_drops(v, s.t1.value_or(0.0), r);
    add_branches(*in.network, v, r);
    return r;
  }
  r.times = times;
  for (const double t : times) {
    for (std::size_t n = 0; n < v.size(); ++n) {
      v[n] = in.node_volts[n].at(t);
    }
    record_drops(v, t, r);
    keep_drops(v, s, r);
    add_branches(*in.network, v, r);
  }
  return r;
}

/// `cosim`: the current the sources feed into the network, averaged over
/// the branch samples (positive into the grid of a power net).
double source_current(const NetInput& in, const SupplyResult& r) {
  double total = 0.0;
  for (const auto& node : in.source_nodes) {
    if (!node) {
      continue;
    }
    for (std::size_t k = 0; k < in.network->resistors.size() && k < r.branch.size(); ++k) {
      const AnalysisResistor& res = in.network->resistors[k];
      const double sign = res.a == *node ? 1.0 : res.b == *node ? -1.0 : 0.0;
      double sum = 0.0;
      for (const double i : r.branch[k]) {
        sum += std::isnan(i) ? 0.0 : i;
      }
      total += r.branch[k].empty() ? 0.0 : sign * sum / static_cast<double>(r.branch[k].size());
    }
  }
  return total;
}

void device_drops(const NetInput& in, SupplyResult& r) {
  std::map<std::string, DeviceDrop> worst;
  for (const LoadPoint& load : in.network->loads) {
    const double d = r.drop[load.node];
    auto [it, added] = worst.try_emplace(load.device, DeviceDrop{load.device, load.node, d, false});
    if (!added && !std::isnan(d) && (std::isnan(it->second.drop_v) || d > it->second.drop_v)) {
      it->second.node = load.node;
      it->second.drop_v = d;
    }
  }
  for (auto& [name, drop] : worst) {
    r.devices.push_back(drop);
  }
}

void summarise(const NetInput& in, SupplyResult& r) {
  for (std::size_t n = 0; n < r.drop.size(); ++n) {
    if (!std::isnan(r.drop[n]) && (!r.max_node || r.drop[n] > r.max_drop_v)) {
      r.max_drop_v = r.drop[n];
      r.max_node = n;
    }
  }
  double sum = 0.0;
  std::size_t count = 0;
  for (const LoadPoint& load : in.network->loads) {
    if (!std::isnan(r.drop[load.node])) {
      sum += r.drop[load.node];
      ++count;
    }
  }
  r.mean_load_drop_v = count == 0 ? 0.0 : sum / static_cast<double>(count);
  for (std::size_t k = 0; k < in.loads.per_load.size(); ++k) {
    const auto [t1, t2] = window_of(in.loads.per_load[k], AnalysisSettings{});
    r.total_current_a += window_average(in.loads.per_load[k], t1, t2);
  }
  if (!in.node_volts.empty()) {
    r.total_current_a = source_current(in, r);
  }
}

double reference_volts(const SupplyResult& r, const std::vector<SupplyResult>& all) {
  if (r.polarity == Polarity::power) {
    return std::abs(r.volts);
  }
  double ref = 0.0;
  for (const SupplyResult& other : all) {
    if (other.polarity == Polarity::power) {
      ref = std::max(ref, std::abs(other.volts));
    }
  }
  return ref;
}

std::string millivolts(double v) {
  return format_f4(v * 1000.0) + " mV";
}

struct Violation {
  const SupplyResult* supply;
  const DeviceDrop* device;
};

diag::Diagnostic violation_diagnostic(const Violation& v, const NetInput& in, const AnalysisSettings& s) {
  const AnalysisNode& node = in.network->nodes[v.device->node];
  const double scale = s.um_per_unit > 0.0 ? s.um_per_unit : 1.0;
  diag::LayoutLocation at{s.cell, static_cast<std::int64_t>(std::llround(node.x_um / scale)),
                          static_cast<std::int64_t>(std::llround(node.y_um / scale))};
  return diag::make_native(codes::kIrBudget,
                           "device " + v.device->device + " on " + v.supply->net + ": drop " +
                               millivolts(v.device->drop_v) + " exceeds the budget of " +
                               millivolts(v.supply->budget_v) + " at (" + format_f4(node.x_um) + ", " +
                               format_f4(node.y_um) + ") um",
                           at);
}

void apply_budgets(const std::vector<NetInput>& nets, const AnalysisSettings& s, IrResult& result,
                   diag::DiagnosticSink& sink) {
  const double fraction = s.dynamic ? 0.10 : 0.05;
  std::vector<std::pair<Violation, std::size_t>> violations;
  for (std::size_t k = 0; k < result.supplies.size(); ++k) {
    SupplyResult& r = result.supplies[k];
    r.budget_v = nets[k].supply.budget_v.value_or(fraction * reference_volts(r, result.supplies));
    for (DeviceDrop& d : r.devices) {
      d.violation = !std::isnan(d.drop_v) && d.drop_v > r.budget_v;
      r.violations += d.violation ? 1U : 0U;
      if (d.violation) {
        violations.push_back({Violation{&r, &d}, k});
      }
    }
  }
  std::stable_sort(violations.begin(), violations.end(), [](const auto& a, const auto& b) {
    return std::tie(b.first.device->drop_v, a.first.device->device) <
           std::tie(a.first.device->drop_v, b.first.device->device);
  });
  for (const auto& [v, k] : violations) {
    sink.emit(violation_diagnostic(v, nets[k], s));
  }
}

void emit_summaries(const std::vector<NetInput>& nets, const IrResult& result, diag::DiagnosticSink& sink) {
  for (std::size_t k = 0; k < result.supplies.size(); ++k) {
    const SupplyResult& r = result.supplies[k];
    const std::string node = r.max_node ? nets[k].network->nodes[*r.max_node].name : std::string{"-"};
    sink.emit(diag::make_native(codes::kIrSummary,
                                "supply " + r.net + " (" + std::string{to_string(r.polarity)} + ", " +
                                    format_f4(r.volts) + " V): maximum drop " + millivolts(r.max_drop_v) + " at " +
                                    node + ", mean load drop " + millivolts(r.mean_load_drop_v) + ", total current " +
                                    format_e6(r.total_current_a) + " A, " + std::to_string(r.violations) +
                                    " violating device(s)"));
  }
}

diag::Status check_time_points(const std::vector<double>& times, const Limits& limits) {
  if (times.size() > limits.dynamic_time_points) {
    return diag::make_native(codes::kLimitTimePoints, "the dynamic run has " + std::to_string(times.size()) +
                                                          " time points; the limit is " +
                                                          std::to_string(limits.dynamic_time_points));
  }
  return diag::Done{};
}

}  // namespace

std::vector<double> time_points(const std::vector<NetInput>& nets, const AnalysisSettings& settings) {
  std::set<double> samples;
  for (const NetInput& in : nets) {
    for (const Waveform& w : in.loads.per_load) {
      samples.insert(w.t.begin(), w.t.end());
    }
    for (const Waveform& w : in.node_volts) {
      samples.insert(w.t.begin(), w.t.end());
    }
  }
  const double t1 = settings.t1.value_or(samples.empty() ? 0.0 : *samples.begin());
  const double t2 = settings.t2.value_or(samples.empty() ? 0.0 : *samples.rbegin());
  std::vector<double> out{t1};
  if (settings.step && *settings.step > 0.0) {
    const auto n = static_cast<std::size_t>(std::ceil((t2 - t1) / *settings.step));
    for (std::size_t k = 1; k < n; ++k) {
      out.push_back(t1 + static_cast<double>(k) * *settings.step);
    }
  } else {
    for (const double t : samples) {
      if (t > t1 && t < t2) {
        out.push_back(t);
      }
    }
  }
  if (t2 > t1) {
    out.push_back(t2);
  }
  return out;
}

std::vector<std::size_t> decimate_min_max(const std::vector<double>& values, std::size_t max_samples) {
  std::vector<std::size_t> out;
  if (values.size() <= max_samples || max_samples < 2) {
    for (std::size_t k = 0; k < values.size() && (max_samples >= 2 || k < max_samples); ++k) {
      out.push_back(k);
    }
    return out;
  }
  const std::size_t buckets = max_samples / 2;
  for (std::size_t b = 0; b < buckets; ++b) {
    const std::size_t lo = b * values.size() / buckets;
    const std::size_t hi = (b + 1) * values.size() / buckets;
    const auto first = values.begin() + static_cast<std::ptrdiff_t>(lo);
    const auto last = values.begin() + static_cast<std::ptrdiff_t>(hi);
    const auto [mn, mx] = std::minmax_element(first, last);
    const auto a = static_cast<std::size_t>(mn - values.begin());
    const auto c = static_cast<std::size_t>(mx - values.begin());
    out.push_back(std::min(a, c));
    if (a != c) {
      out.push_back(std::max(a, c));
    }
  }
  return out;
}

diag::Outcome<IrResult> analyse(const std::vector<NetInput>& nets, const AnalysisSettings& settings,
                                diag::DiagnosticSink& sink) {
  IrResult result;
  std::vector<double> times;
  if (settings.dynamic) {
    times = time_points(nets, settings);
    if (diag::Status st = check_time_points(times, settings.limits); !st.ok()) {
      return st.error();
    }
  }
  for (const NetInput& in : nets) {
    auto solved = !in.node_volts.empty() ? diag::Outcome<SupplyResult>{cosim_net(in, times, settings)}
                  : settings.dynamic         ? solve_dynamic_net(in, times, settings, sink)
                                             : solve_static_net(in, settings, sink);
    if (!solved.ok()) {
      return solved.error();
    }
    SupplyResult r = std::move(solved).value();
    device_drops(in, r);
    summarise(in, r);
    result.estimated = result.estimated || in.loads.estimated;
    result.supplies.push_back(std::move(r));
  }
  apply_budgets(nets, settings, result, sink);
  emit_summaries(nets, result, sink);
  return result;
}

}  // namespace hefesto::reliability
