// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Comparing runs (hefesto/digital/results/compare.hpp; digital-flow-results
// "Comparing runs"; Q-DIGITAL-29). Native.
//
// Owner: RESULTS.

#include "hefesto/digital/results/compare.hpp"

#include <array>
#include <cmath>
#include <cstdio>
#include <map>

#include "hefesto/digital/codes.hpp"

namespace hefesto::digital::results {

namespace {

std::string general(double value) {
  std::array<char, 64> buffer{};
  std::snprintf(buffer.data(), buffer.size(), "%.12g", value);
  return std::string{buffer.data()};
}

std::string percent(double value) {
  std::array<char, 64> buffer{};
  std::snprintf(buffer.data(), buffer.size(), "%.2f", value);
  return std::string{buffer.data()} + " %";
}

Verdict verdict_of(double difference, int direction) {
  if (direction == 0) {
    return Verdict::none;
  }
  if (difference == 0.0) {
    return Verdict::same;
  }
  return (difference < 0.0) == (direction < 0) ? Verdict::better : Verdict::worse;
}

Delta delta_of(const Metric* base, const Metric* other, int direction) {
  Delta d;
  if (base == nullptr || other == nullptr || !base->number || !other->number) {
    return d;
  }
  const double difference = *other->number - *base->number;
  d.absolute = general(difference == 0.0 ? 0.0 : difference);
  if (*base->number != 0.0) {
    d.relative = percent(difference / std::fabs(*base->number) * 100.0);
  }
  d.verdict = verdict_of(difference, direction);
  return d;
}

std::vector<MetricComparison> compare_metrics(std::span<const RunResults* const> runs, std::size_t baseline) {
  std::vector<MetricComparison> out;
  std::map<std::string, std::size_t, std::less<>> index;
  for (const RunResults* run : runs) {
    for (const Metric& m : run->metrics.items) {
      if (index.try_emplace(m.name, out.size()).second) {
        out.push_back(MetricComparison{m.name, {}, {}});
      }
    }
  }
  std::vector<MetricIndex> indexes;
  indexes.reserve(runs.size());
  for (const RunResults* run : runs) {
    indexes.emplace_back(run->metrics);
  }
  for (MetricComparison& row : out) {
    const Metric* base = indexes[baseline].find(row.name);
    const int direction = metric_direction(row.name);
    for (const MetricIndex& run_index : indexes) {
      const Metric* m = run_index.find(row.name);
      row.values.push_back(m != nullptr ? std::optional{m->text} : std::nullopt);
      row.deltas.push_back(delta_of(base, m, direction));
    }
  }
  return out;
}

std::vector<ConfigChange> compare_config(const RunResults& base, const RunResults& other) {
  std::vector<ConfigChange> out;
  const std::map<std::string, std::string> before(base.config.begin(), base.config.end());
  const std::map<std::string, std::string> after(other.config.begin(), other.config.end());
  for (const auto& [key, value] : base.config) {
    const auto it = after.find(key);
    if (it == after.end()) {
      out.push_back(ConfigChange{key, ChangeKind::removed, value, {}});
    } else if (it->second != value) {
      out.push_back(ConfigChange{key, ChangeKind::changed, value, it->second});
    }
  }
  for (const auto& [key, value] : other.config) {
    if (!before.contains(key)) {
      out.push_back(ConfigChange{key, ChangeKind::added, {}, value});
    }
  }
  return out;
}

std::vector<EnvironmentChange> compare_environment(const RunSummary& a, const RunSummary& b) {
  std::vector<EnvironmentChange> out;
  const std::array<std::pair<std::string_view, std::pair<const std::string*, const std::string*>>, 3> fields = {{
      {"librelane_version", {&a.librelane_version, &b.librelane_version}},
      {"pdk_commit", {&a.pdk_commit, &b.pdk_commit}},
      {"scl", {&a.scl, &b.scl}},
  }};
  for (const auto& [name, values] : fields) {
    if (*values.first != *values.second) {
      out.push_back(EnvironmentChange{std::string{name}, *values.first, *values.second});
    }
  }
  return out;
}

const char* change_name(ChangeKind kind) noexcept {
  switch (kind) {
    case ChangeKind::added:
      return "added";
    case ChangeKind::removed:
      return "removed";
    case ChangeKind::changed:
      return "changed";
  }
  return "changed";
}

}  // namespace

std::string_view verdict_name(Verdict verdict) noexcept {
  switch (verdict) {
    case Verdict::better:
      return "better";
    case Verdict::worse:
      return "worse";
    case Verdict::same:
      return "same";
    case Verdict::none:
      return "";
  }
  return "";
}

RunComparison compare_runs(const RunResults& baseline, const RunResults& other) {
  const std::array<const RunResults*, 2> runs{&baseline, &other};
  return compare_runs(runs, 0);
}

RunComparison compare_runs(std::span<const RunResults* const> runs, std::size_t baseline) {
  RunComparison out;
  if (runs.empty()) {
    return out;
  }
  out.baseline = baseline < runs.size() ? baseline : 0;
  const RunResults& base = *runs[out.baseline];
  for (const RunResults* run : runs) {
    out.tags.push_back(run->summary.tag);
    if (run->summary.design != base.summary.design) {
      out.diagnostics.push_back(diag::make(codes::kDifferentDesigns, "Runs " + base.summary.tag + " (" +
                                                                         base.summary.design + ") and " +
                                                                         run->summary.tag + " (" + run->summary.design +
                                                                         ") belong to different designs."));
    }
  }
  out.metrics = compare_metrics(runs, out.baseline);
  const std::size_t other = out.baseline == 0 ? (runs.size() > 1 ? 1 : 0) : 0;
  out.config = compare_config(base, *runs[other]);
  out.environment = compare_environment(base.summary, runs[other]->summary);
  out.layout_diff_notice =
      "Layout comparison needs capability hefesto-collaboration-and-diff, which is not available yet.";
  out.diagnostics.push_back(diag::make(codes::kLayoutDiff, out.layout_diff_notice));
  return out;
}

std::string comparison_text(const RunComparison& c) {
  std::string out = "baseline " + (c.tags.empty() ? std::string{} : c.tags[c.baseline]) + "\n";
  for (const MetricComparison& m : c.metrics) {
    out += m.name;
    for (std::size_t i = 0; i < m.values.size(); ++i) {
      out += "\t" + m.values[i].value_or("-");
      if (i != c.baseline) {
        out += " (" + m.deltas[i].absolute + ", " + m.deltas[i].relative +
               (m.deltas[i].verdict == Verdict::none ? "" : ", " + std::string{verdict_name(m.deltas[i].verdict)}) +
               ")";
      }
    }
    out += "\n";
  }
  for (const ConfigChange& ch : c.config) {
    out += "config " + ch.key + " " + change_name(ch.kind) + ": " + ch.before + " -> " + ch.after + "\n";
  }
  for (const EnvironmentChange& e : c.environment) {
    out += "environment " + e.field + ": " + e.before + " -> " + e.after + "\n";
  }
  out += "layout: " + c.layout_diff_notice + "\n";
  return out;
}

}  // namespace hefesto::digital::results
