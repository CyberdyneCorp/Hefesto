// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Load currents (capability reliability-ir-drop, "Load current sources",
// "Static analysis"; design D8).
//
// Owner: IR.

#include "hefesto/reliability/ir/loads.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <set>
#include <string>
#include <utility>

#include "hefesto/reliability/codes.hpp"
#include "hefesto/reliability/store/format.hpp"

namespace hefesto::reliability {

namespace {

std::string lower(std::string_view text) {
  std::string out{text};
  std::transform(out.begin(), out.end(), out.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return out;
}

double lerp(double t0, double i0, double t1, double i1, double t) noexcept {
  return t1 == t0 ? i1 : i0 + (i1 - i0) * (t - t0) / (t1 - t0);
}

/// The job's vectors by lower-case name.
std::map<std::string, const sim::Vector*, std::less<>> index_vectors(const std::vector<sim::Vector>& vectors) {
  std::map<std::string, const sim::Vector*, std::less<>> out;
  for (const sim::Vector& v : vectors) {
    out.emplace(lower(v.name), &v);
  }
  return out;
}

/// The current of one load point, or false when a vector is missing.
bool point_current(const LoadPoint& load, const DeviceCurrentEntry& entry,
                   const std::map<std::string, const sim::Vector*, std::less<>>& by_name, std::string_view prefix,
                   std::size_t samples, std::vector<double>& out) {
  out.assign(samples, 0.0);
  for (const std::string& terminal : load.terminals) {
    const auto name = terminal_vector(entry, terminal, std::string{prefix} + load.device);
    const auto it = name ? by_name.find(*name) : by_name.end();
    if (it == by_name.end() || it->second->real.size() != samples) {
      return false;
    }
    const double sign = entry.terminals.find(terminal)->second.sign;
    for (std::size_t k = 0; k < samples; ++k) {
      out[k] += sign * it->second->real[k];
    }
  }
  return true;
}

diag::Diagnostic missing_currents(const std::set<std::string>& devices) {
  std::string list;
  std::size_t shown = 0;
  for (const std::string& d : devices) {
    if (shown == 20) {
      list += ", ...";
      break;
    }
    list += (shown++ == 0 ? "" : ", ") + d;
  }
  return diag::make_native(codes::kIrMissingCurrents,
                           "the job has no saved current for " + std::to_string(devices.size()) +
                               " device(s): " + list + "; enable \"save currents\" and run again");
}

/// Devices with their load points: name -> indices into network.loads.
std::map<std::string, std::vector<std::size_t>, std::less<>> devices_of(const AnalysisNetwork& network) {
  std::map<std::string, std::vector<std::size_t>, std::less<>> out;
  for (std::size_t k = 0; k < network.loads.size(); ++k) {
    out[network.loads[k].device].push_back(k);
  }
  return out;
}

std::string_view trim(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) {
    s.remove_prefix(1);
  }
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) {
    s.remove_suffix(1);
  }
  return s;
}

diag::Diagnostic table_limit(std::string_view name, std::string what) {
  return diag::make_native(codes::kLimitCurrentTable, "current table " + std::string{name} + ": " + std::move(what) +
                                                          "; no load current is applied");
}

/// One data row `device,current_A` into `table`; false when malformed.
bool read_row(std::string_view line, CurrentTable& table) {
  const std::size_t comma = line.find(',');
  if (comma == std::string_view::npos) {
    return false;
  }
  const std::string_view device = trim(line.substr(0, comma));
  const auto value = parse_double(trim(line.substr(comma + 1)));
  if (device.empty() || !value) {
    return false;
  }
  table[std::string{device}] = *value;
  return true;
}

}  // namespace

double Waveform::at(double time) const noexcept {
  if (i.empty()) {
    return 0.0;
  }
  if (t.empty() || t.size() != i.size() || time <= t.front()) {
    return i.front();
  }
  if (time >= t.back()) {
    return i.back();
  }
  const auto hi = static_cast<std::size_t>(std::upper_bound(t.begin(), t.end(), time) - t.begin());
  return lerp(t[hi - 1], i[hi - 1], t[hi], i[hi], time);
}

double window_average(const Waveform& w, double t1, double t2) noexcept {
  if (w.constant() || !(t2 > t1)) {
    return w.at(t1);
  }
  double area = 0.0;
  double prev_t = t1;
  double prev_i = w.at(t1);
  for (std::size_t k = 0; k < w.t.size(); ++k) {
    if (w.t[k] <= t1 || w.t[k] >= t2) {
      continue;
    }
    area += (w.t[k] - prev_t) * (prev_i + w.i[k]) / 2.0;
    prev_t = w.t[k];
    prev_i = w.i[k];
  }
  area += (t2 - prev_t) * (prev_i + w.at(t2)) / 2.0;
  return area / (t2 - t1);
}

diag::Outcome<NetLoads> sim_loads(const AnalysisNetwork& network, const DeviceCurrentMap& map,
                                  const std::vector<sim::Vector>& vectors, std::string_view prefix) {
  const auto by_name = index_vectors(vectors);
  const auto time = by_name.find("time");
  const bool transient = time != by_name.end();
  const std::size_t samples = transient ? time->second->real.size() : 1;
  NetLoads out;
  std::set<std::string> missing;
  for (const LoadPoint& load : network.loads) {
    Waveform w;
    if (transient) {
      w.t = time->second->real;
    }
    const DeviceCurrentEntry* entry = load.black_box ? nullptr : map.find(load.model);
    if (load.black_box) {
      w.i.assign(samples, 0.0);
    } else if (entry == nullptr || !point_current(load, *entry, by_name, prefix, samples, w.i)) {
      missing.insert(load.device);
    }
    out.per_load.push_back(std::move(w));
  }
  if (!missing.empty()) {
    return missing_currents(missing);
  }
  return out;
}

NetLoads estimate_loads(const AnalysisNetwork& network, double total_a, Polarity polarity) {
  const auto devices = devices_of(network);
  double total_w = 0.0;
  std::size_t mos = 0;
  for (const auto& [name, points] : devices) {
    const double w = network.loads[points.front()].width_um;
    total_w += w;
    mos += w > 0.0 ? 1U : 0U;
  }
  const double n = static_cast<double>(devices.size());
  const double signed_total = polarity == Polarity::ground ? -total_a : total_a;
  NetLoads out;
  out.estimated = true;
  out.per_load.resize(network.loads.size());
  for (const auto& [name, points] : devices) {
    const double w = network.loads[points.front()].width_um;
    const double share = w > 0.0 ? signed_total * (static_cast<double>(mos) / n) * (w / total_w) : signed_total / n;
    for (const std::size_t k : points) {
      out.per_load[k].i = {share / static_cast<double>(points.size())};
    }
  }
  return out;
}

diag::Outcome<CurrentTable> parse_current_table(std::string_view text, std::string_view name, const Limits& limits) {
  if (text.size() > limits.current_table_bytes) {
    return table_limit(name, "the file is larger than the limit of " + std::to_string(limits.current_table_bytes) +
                                 " bytes");
  }
  CurrentTable table;
  std::size_t line_no = 0;
  std::size_t rows = 0;
  while (!text.empty()) {
    const std::size_t nl = text.find('\n');
    const std::string_view line = trim(text.substr(0, nl));
    text.remove_prefix(nl == std::string_view::npos ? text.size() : nl + 1);
    if (line_no++ == 0 || line.empty()) {
      continue;  // the header row
    }
    if (++rows > limits.current_table_rows) {
      return table_limit(name, "more than the limit of " + std::to_string(limits.current_table_rows) + " rows");
    }
    if (!read_row(line, table)) {
      return diag::make_native(codes::kIrTable, "current table " + std::string{name} + " line " +
                                                    std::to_string(line_no) + ": expected `device,current_A`");
    }
  }
  return table;
}

NetLoads table_loads(const AnalysisNetwork& network, const CurrentTable& table) {
  NetLoads out;
  out.estimated = true;
  out.per_load.resize(network.loads.size());
  for (auto& w : out.per_load) {
    w.i = {0.0};
  }
  for (const auto& [name, points] : devices_of(network)) {
    const auto it = table.find(name);
    if (it == table.end()) {
      continue;
    }
    for (const std::size_t k : points) {
      out.per_load[k].i = {it->second / static_cast<double>(points.size())};
    }
  }
  return out;
}

}  // namespace hefesto::reliability
