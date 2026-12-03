// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// See sampling.hpp. Added in M9 R5.
//
// Owner: SIMPROBE.

#include "sim/probe/sampling.hpp"

#include <algorithm>
#include <cmath>
#include <locale>
#include <sstream>

namespace hefesto::sim::probe_detail {

namespace {

std::string number(double value) {
  std::ostringstream out;
  out.imbue(std::locale::classic());
  out << value;
  return out.str();
}

bool between(double t, double a, double b) noexcept {
  return (a <= t && t <= b) || (b <= t && t <= a);
}

}  // namespace

std::string lower(std::string_view name) {
  std::string out{name};
  std::transform(out.begin(), out.end(), out.begin(),
                 [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
  return out;
}

diag::Outcome<const std::vector<Vector>*> completed_vectors(const Job& job) {
  if (job.state != JobState::completed || job.vectors == nullptr || job.vectors->empty()) {
    return diag::make("SIM-PROBE-005", "job " + job.id + " has no completed result");
  }
  return job.vectors.get();
}

diag::Outcome<const NetNameMap*> name_map(const Job& job) {
  if (job.names == nullptr || job.names->empty()) {
    return diag::make("SIM-PROBE-007", "job " + job.id + " has no net name map (a raw or imported deck)");
  }
  return job.names.get();
}

diag::Outcome<SamplePoint> locate(const std::vector<Vector>& vectors, double time) {
  if (std::any_of(vectors.begin(), vectors.end(), [](const Vector& v) { return v.complex; })) {
    return diag::make("SIM-PROBE-012", "a complex plot (ac, noise) has no overlay values");
  }
  const std::vector<double>& scale = vectors.front().real;
  if (scale.size() == 1) {
    return SamplePoint{};  // `op`: one point, time ignored
  }
  for (std::size_t i = 0; std::isfinite(time) && i + 1 < scale.size(); ++i) {
    if (between(time, scale[i], scale[i + 1])) {
      const double span = scale[i + 1] - scale[i];
      return SamplePoint{i, span == 0.0 ? 0.0 : (time - scale[i]) / span};
    }
  }
  const std::string range = scale.empty() ? std::string{"no samples"}
                                          : number(scale.front()) + " to " + number(scale.back());
  return diag::make("SIM-PROBE-006", "time " + number(time) + " is outside the plot scale (" + range + ")");
}

double value_at(const Vector& v, SamplePoint at) noexcept {
  if (at.index >= v.real.size()) {
    return std::nan("");
  }
  const double a = v.real[at.index];
  if (at.fraction == 0.0 || at.index + 1 >= v.real.size()) {
    return a;
  }
  return a + at.fraction * (v.real[at.index + 1] - a);
}

VectorIndex::VectorIndex(const std::vector<Vector>& vectors) : vectors_(&vectors) {
  for (std::size_t i = 0; i < vectors.size(); ++i) {
    std::string key = lower(vectors[i].name);
    if (key.size() > 3 && key.starts_with("v(") && key.back() == ')' && key.find(',') == std::string::npos) {
      by_name_.try_emplace(key.substr(2, key.size() - 3), i);
    }
    by_name_.try_emplace(std::move(key), i);
  }
}

const Vector* VectorIndex::find(std::string_view name) const {
  const auto it = by_name_.find(lower(name));
  return it == by_name_.end() ? nullptr : &(*vectors_)[it->second];
}

bool net_value_entry(const NetNameMap& map, const NetNameEntry& entry) {
  return entry.rnode.empty() || map.find_layout_name(entry.layout_name) == &entry;
}

}  // namespace hefesto::sim::probe_detail
