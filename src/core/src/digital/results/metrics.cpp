// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Metrics, gates and directions (hefesto/digital/results/metrics.hpp;
// digital-flow-results "Metrics model", "Metric evaluation"). Native.
//
// Owner: RESULTS.

#include "hefesto/digital/results/metrics.hpp"

#include <algorithm>
#include <array>
#include <map>

#include "digital/reports/text_util.hpp"
#include "digital/results/json_scan.hpp"
#include "hefesto/digital/codes.hpp"

namespace hefesto::digital::results {

namespace {

constexpr std::string_view kMetricsWhat = "metrics.json";

std::vector<std::string_view> split_name(std::string_view full) {
  std::vector<std::string_view> parts;
  std::size_t pos = 0;
  for (;;) {
    const std::size_t at = full.find("__", pos);
    parts.push_back(full.substr(pos, at == std::string_view::npos ? std::string_view::npos : at - pos));
    if (at == std::string_view::npos) {
      return parts;
    }
    pos = at + 2;
  }
}

MetricKind kind_of(detail::JsonKind kind) noexcept {
  switch (kind) {
    case detail::JsonKind::number:
      return MetricKind::number;
    case detail::JsonKind::string:
      return MetricKind::string;
    case detail::JsonKind::boolean:
      return MetricKind::boolean;
    case detail::JsonKind::null:
      return MetricKind::null;
    case detail::JsonKind::object:
    case detail::JsonKind::array:
      return MetricKind::other;
  }
  return MetricKind::other;
}

Metric to_metric(detail::RawMember&& m) {
  Metric metric;
  metric.name = std::move(m.key);
  metric.kind = kind_of(m.kind);
  metric.text = metric.kind == MetricKind::string ? std::move(m.string) : std::string{m.text};
  double value = 0.0;
  if (metric.kind == MetricKind::number && detail::number_value(m.text, value)) {
    metric.number = value;
  }
  return metric;
}

Metrics read_object(std::string_view text, const ResultLimits& limits) {
  Metrics out;
  if (text.size() > limits.metrics_bytes) {
    out.truncated = true;
    out.diagnostics.push_back(reports::detail::limit_reached(kMetricsWhat, "bytes", limits.metrics_bytes));
    return out;
  }
  std::size_t pos = 0;
  std::string error;
  const bool ok = detail::scan_object(
      text, pos, limits.run_json_depth,
      [&](detail::RawMember&& m) {
        if (out.items.size() == limits.metrics) {
          out.truncated = true;
          out.diagnostics.push_back(reports::detail::limit_reached(kMetricsWhat, "metrics", limits.metrics));
          return false;
        }
        out.items.push_back(to_metric(std::move(m)));
        return true;
      },
      error);
  if (!ok) {
    out.diagnostics.push_back(diag::make(codes::kMalformedReport, std::string{kMetricsWhat} + " is malformed near byte " +
                                                                      std::to_string(pos) + " (" + error +
                                                                      "); the metrics before it are kept."));
  }
  return out;
}

struct GateEntry {
  std::string_view metric;
  GateOp op;
};

constexpr std::array<GateEntry, 15> kDefaultGates = {{
    {"magic__drc_error__count", GateOp::greater},
    {"klayout__drc_error__count", GateOp::greater},
    {"route__drc_errors", GateOp::greater},
    {"magic__illegal_overlap__count", GateOp::greater},
    {"design__lvs_error__count", GateOp::greater},
    {"route__antenna_violation__count", GateOp::greater},
    {"design__xor_difference__count", GateOp::greater},
    {"design__power_grid_violation__count", GateOp::greater},
    {"design__critical_disconnected_pin__count", GateOp::greater},
    {"timing__setup_vio__count", GateOp::greater},
    {"timing__hold_vio__count", GateOp::greater},
    {"design__max_slew_violation__count", GateOp::greater},
    {"design__max_cap_violation__count", GateOp::greater},
    {"timing__setup__ws", GateOp::less},
    {"timing__hold__ws", GateOp::less},
}};

constexpr std::array<std::string_view, 6> kLowerBetter = {"design__instance__area", "design__instance__count",
                                                          "design__die__area",      "route__wirelength__max",
                                                          "ir__drop__worst",        "ir__drop__avg"};

GateState state_of(const Metric* metric, const Gate& gate) {
  if (metric == nullptr || !metric->number) {
    return GateState::not_available;
  }
  const double v = *metric->number;
  const bool fails = gate.op == GateOp::greater ? v > gate.threshold : v < gate.threshold;
  return fails ? GateState::fail : GateState::pass;
}

diag::Diagnostic gate_warning(std::string text) {
  diag::Diagnostic d = diag::make(codes::kMalformedReport, std::move(text));
  d.severity = diag::Severity::warning;
  return d;
}

// One `gates` entry; nullopt (with a warning) when malformed.
std::optional<Gate> gate_entry(std::string_view entry, std::size_t index, const ResultLimits& limits,
                               std::vector<diag::Diagnostic>& warnings) {
  Gate gate;
  bool has_op = false;
  bool has_threshold = false;
  std::size_t pos = 0;
  std::string error;
  const bool ok = detail::scan_object(
      entry, pos, limits.run_json_depth,
      [&](detail::RawMember&& m) {
        if (m.key == "metric" && m.kind == detail::JsonKind::string) {
          gate.metric = m.string;
        } else if (m.key == "fails_when" && (m.string == ">" || m.string == "<")) {
          gate.op = m.string == ">" ? GateOp::greater : GateOp::less;
          has_op = true;
        } else if (m.key == "threshold" && m.kind == detail::JsonKind::number &&
                   detail::number_value(m.text, gate.threshold)) {
          gate.threshold_text = std::string{m.text};
          has_threshold = true;
        }
        return true;
      },
      error);
  if (!ok || gate.metric.empty() || !has_op || !has_threshold) {
    warnings.push_back(gate_warning("digital.json gate " + std::to_string(index + 1) +
                                    " needs \"metric\", \"fails_when\" (\">\" or \"<\") and a numeric "
                                    "\"threshold\"; it is skipped."));
    return std::nullopt;
  }
  return gate;
}

// Depth change of one character outside strings.
int depth_step(char c) noexcept {
  if (c == '{' || c == '[') {
    return 1;
  }
  return c == '}' || c == ']' ? -1 : 0;
}

// An element ends at a comma (always one, even empty) or at the closing
// bracket (none when the array is empty).
void push_element(std::vector<std::string_view>& out, std::string_view element, bool at_comma) {
  if (!element.empty() || at_comma) {
    out.push_back(element);
  }
}

// The elements of a JSON array text, as trimmed source views (every kind),
// at most `max + 1` of them so the caller can tell the limit was passed.
std::vector<std::string_view> array_elements(std::string_view array, std::size_t max) {
  std::vector<std::string_view> out;
  int depth = 0;
  std::size_t start = 1;
  bool in_string = false;
  for (std::size_t i = 0; i < array.size() && out.size() <= max; ++i) {
    const char c = array[i];
    if (in_string) {
      i += c == '\\' ? 1 : 0;
      in_string = c != '"';
      continue;
    }
    in_string = c == '"';
    depth += depth_step(c);
    const bool separates = (depth == 1 && c == ',') || (depth == 0 && c == ']');
    if (separates) {
      const std::string_view element = reports::detail::trim(array.substr(start, i - start));
      push_element(out, element, c == ',');
      start = i + 1;
    }
  }
  return out;
}

}  // namespace

MetricIndex::MetricIndex(const Metrics& metrics) {
  index_.reserve(metrics.items.size());
  for (const Metric& m : metrics.items) {
    index_.try_emplace(m.name, &m);  // the first occurrence, as Metrics::find
  }
}

const Metric* MetricIndex::find(std::string_view name) const {
  const auto it = index_.find(name);
  return it == index_.end() ? nullptr : it->second;
}

MetricName parse_metric_name(std::string_view full) {
  MetricName out;
  out.full = std::string{full};
  const auto parts = split_name(full);
  std::vector<std::string_view> names;
  for (std::size_t i = 1; i < parts.size(); ++i) {
    const std::size_t colon = parts[i].find(':');
    if (colon != std::string_view::npos && colon > 0 && colon + 1 < parts[i].size()) {
      out.dimensions.emplace_back(parts[i].substr(0, colon), parts[i].substr(colon + 1));
    } else if (out.dimensions.empty()) {
      names.push_back(parts[i]);
    } else {
      out.dimensions.emplace_back(std::string{}, parts[i]);  // a plain modifier after a dimension
    }
  }
  const bool empty_part = std::any_of(parts.begin(), parts.end(), [](std::string_view p) { return p.empty(); });
  if (parts.size() < 2 || names.empty() || empty_part || parts[0].find(':') != std::string_view::npos) {
    out.other = true;
    out.category = "other";
    out.base = out.full;
    out.dimensions.clear();
    return out;
  }
  out.category = std::string{parts[0]};
  for (const std::string_view n : names) {
    out.base += (out.base.empty() ? "" : "__") + std::string{n};
  }
  return out;
}

const Metric* Metrics::find(std::string_view name) const noexcept {
  const auto it = std::find_if(items.begin(), items.end(), [&](const Metric& m) { return m.name == name; });
  return it == items.end() ? nullptr : &*it;
}

Metrics read_metrics_json(std::string_view text, const ResultLimits& limits) {
  return read_object(text, limits);
}

Metrics read_state_metrics(std::string_view state_out, const ResultLimits& limits) {
  if (state_out.size() > limits.run_json_bytes) {
    Metrics out;
    out.truncated = true;
    out.diagnostics.push_back(reports::detail::limit_reached("state_out.json", "bytes", limits.run_json_bytes));
    return out;
  }
  const std::string_view member = detail::top_level_member(state_out, "metrics", limits.run_json_depth);
  if (member.empty() || member.front() != '{') {
    return Metrics{};
  }
  return read_object(member, limits);
}

std::vector<MetricGroup> group_metrics(const Metrics& metrics) {
  std::vector<MetricGroup> groups;
  std::map<std::string, std::size_t> group_index;
  std::map<std::pair<std::size_t, std::string>, std::size_t> row_index;
  for (const Metric& m : metrics.items) {
    const MetricName name = parse_metric_name(m.name);
    const auto [g, new_group] = group_index.try_emplace(name.category, groups.size());
    if (new_group) {
      groups.push_back(MetricGroup{name.category, {}});
    }
    MetricGroup& group = groups[g->second];
    const auto [r, new_row] = row_index.try_emplace({g->second, name.base}, group.rows.size());
    if (new_row) {
      group.rows.push_back(MetricRow{name.base, std::nullopt, {}});
    }
    MetricRow& row = group.rows[r->second];
    if (name.dimensions.empty()) {
      row.aggregate = m.text;
      continue;
    }
    std::string column;
    for (const auto& [key, value] : name.dimensions) {
      column += (column.empty() ? "" : ",") + value;
    }
    row.columns.emplace_back(std::move(column), m.text);
  }
  std::stable_partition(groups.begin(), groups.end(), [](const MetricGroup& g) { return g.category != "other"; });
  return groups;
}

GateSet default_gates() {
  GateSet set;
  for (const GateEntry& e : kDefaultGates) {
    set.gates.push_back(Gate{std::string{e.metric}, e.op, 0.0, "0"});
  }
  return set;
}

GateSet parse_design_gates(std::string_view digital_json, const ResultLimits& limits) {
  GateSet defaults = default_gates();
  if (digital_json.size() > limits.run_json_bytes) {
    defaults.warnings.push_back(reports::detail::limit_reached("digital.json", "bytes", limits.run_json_bytes));
    return defaults;
  }
  std::string_view gates_text;
  std::size_t pos = 0;
  std::string error;
  const bool ok = detail::scan_object(
      digital_json, pos, limits.run_json_depth,
      [&](detail::RawMember&& m) {
        if (m.key == "gates") {
          gates_text = m.kind == detail::JsonKind::array ? m.text : std::string_view{"x"};
        }
        return true;
      },
      error);
  if (!ok || gates_text == "x") {
    defaults.warnings.push_back(gate_warning("digital.json is malformed or its \"gates\" member is not an array; "
                                             "the default gates are used."));
    return defaults;
  }
  if (gates_text.empty()) {
    return defaults;
  }
  GateSet set;
  set.from_design = true;
  auto entries = array_elements(gates_text, limits.gates);
  if (entries.size() > limits.gates) {
    entries.resize(limits.gates);
    set.warnings.push_back(reports::detail::limit_reached("digital.json", "gates", limits.gates));
  }
  for (std::size_t i = 0; i < entries.size(); ++i) {
    if (auto gate = gate_entry(entries[i], i, limits, set.warnings)) {
      set.gates.push_back(std::move(*gate));
    }
  }
  return set;
}

GateSet read_design_gates(platform::FileSystem& files, const platform::Path& design_dir, const ResultLimits& limits) {
  const platform::Path path = design_dir / ".hefesto" / "digital.json";
  if (!files.exists(path)) {
    return default_gates();
  }
  auto text = files.read_at_most(path, to_size(limits.run_json_bytes + 1));
  if (!text.ok()) {
    GateSet set = default_gates();
    set.warnings.push_back(gate_warning(path.generic_string() + " cannot be read; the default gates are used."));
    return set;
  }
  return parse_design_gates(text.value(), limits);
}

std::string_view gate_state_name(GateState state) noexcept {
  switch (state) {
    case GateState::pass:
      return "pass";
    case GateState::fail:
      return "fail";
    case GateState::not_available:
      return "not available";
  }
  return "not available";
}

std::size_t GateTable::count(GateState state) const noexcept {
  return static_cast<std::size_t>(
      std::count_if(rows.begin(), rows.end(), [state](const GateRow& r) { return r.state == state; }));
}

GateTable evaluate_gates(const Metrics& metrics, const GateSet& gates) {
  GateTable table;
  const MetricIndex index{metrics};
  for (const Gate& gate : gates.gates) {
    const Metric* metric = index.find(gate.metric);
    GateRow row{gate, state_of(metric, gate), {}};
    if (row.state != GateState::not_available) {
      row.value = metric->text;
    }
    table.rows.push_back(std::move(row));
  }
  return table;
}

int metric_direction(std::string_view name) {
  const MetricName parsed = parse_metric_name(name);
  const std::string plain = parsed.other ? parsed.full : parsed.category + "__" + parsed.base;
  if (plain == "timing__setup__ws" || plain == "timing__hold__ws") {
    return 1;
  }
  const bool lower = std::any_of(kDefaultGates.begin(), kDefaultGates.end(),
                                 [&](const GateEntry& e) { return e.op == GateOp::greater && e.metric == plain; }) ||
                     std::find(kLowerBetter.begin(), kLowerBetter.end(), plain) != kLowerBetter.end();
  return lower ? -1 : 0;
}

}  // namespace hefesto::digital::results
