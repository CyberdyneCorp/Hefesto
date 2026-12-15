// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// read_results and the run summary (hefesto/digital/results/summary.hpp;
// digital-flow-results "Run summary"; digital-flow-run "Run directory
// layout"). Every file is optional (Q-DIGITAL-3); JSON files are read
// under the Q-DIGITAL-18 limits. Native.
//
// Owner: RESULTS.

#include "hefesto/digital/results/summary.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <map>

#include <nlohmann/json.hpp>

#include "digital/reports/text_util.hpp"
#include "digital/results/json_scan.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/run/status.hpp"

namespace hefesto::digital::results {

namespace {

using OrderedJson = nlohmann::ordered_json;
using reports::detail::limit_reached;

std::size_t json_depth(std::string_view text) noexcept {
  std::size_t depth = 0;
  std::size_t deepest = 0;
  bool in_string = false;
  for (std::size_t i = 0; i < text.size(); ++i) {
    const char c = text[i];
    if (in_string) {
      i += c == '\\' ? 1 : 0;
      in_string = c != '"';
    } else if (c == '"') {
      in_string = true;
    } else if (c == '{' || c == '[') {
      deepest = std::max(deepest, ++depth);
    } else if ((c == '}' || c == ']') && depth > 0) {
      --depth;
    }
  }
  return deepest;
}

diag::Diagnostic malformed_file(const platform::Path& path, std::string_view why) {
  return diag::make(codes::kMalformedReport, path.generic_string() + " " + std::string{why} +
                                                 "; its fields are shown as unknown and the rest of the run is shown.");
}

// A run JSON file as an object; nullopt when missing (silently) or unusable (with a diagnostic).
std::optional<OrderedJson> read_json_object(platform::FileSystem& files, const platform::Path& path,
                                            const ResultLimits& limits, std::vector<diag::Diagnostic>& diags) {
  if (!files.exists(path)) {
    return std::nullopt;
  }
  auto text = files.read_at_most(path, to_size(limits.run_json_bytes + 1));
  if (!text.ok()) {
    diags.push_back(malformed_file(path, "cannot be read"));
    return std::nullopt;
  }
  if (text.value().size() > limits.run_json_bytes) {
    diags.push_back(limit_reached(path.filename().string(), "bytes", limits.run_json_bytes));
    return std::nullopt;
  }
  if (json_depth(text.value()) > limits.run_json_depth) {
    diags.push_back(limit_reached(path.filename().string(), "nesting depth", limits.run_json_depth));
    return std::nullopt;
  }
  OrderedJson json = OrderedJson::parse(text.value(), nullptr, /*allow_exceptions=*/false);
  if (json.is_discarded() || !json.is_object()) {
    diags.push_back(malformed_file(path, "is not a JSON object"));
    return std::nullopt;
  }
  return json;
}

std::optional<std::string> string_at(const OrderedJson& object, std::string_view key) {
  const auto it = object.find(key);
  if (it == object.end() || !it->is_string() || it->get_ref<const std::string&>().empty()) {
    return std::nullopt;
  }
  return it->get<std::string>();
}

const OrderedJson& member_object(const OrderedJson& object, std::string_view key) {
  static const OrderedJson kEmpty = OrderedJson::object();
  const auto it = object.find(key);
  return it != object.end() && it->is_object() ? *it : kEmpty;
}

void set_if(std::string& field, const std::optional<std::string>& value) {
  if (value) {
    field = *value;
  }
}

std::optional<std::string> flow_from_argv(const OrderedJson& record) {
  const auto it = record.find("argv");
  if (it == record.end() || !it->is_array()) {
    return std::nullopt;
  }
  for (std::size_t i = 0; i + 1 < it->size(); ++i) {
    if ((*it)[i] == "--flow" && (*it)[i + 1].is_string()) {
      return (*it)[i + 1].get<std::string>();
    }
  }
  return std::nullopt;
}

void apply_record(const OrderedJson& record, RunSummary& s) {
  s.has_record = true;
  set_if(s.status, string_at(record, "status"));
  set_if(s.started, string_at(record, "started"));
  set_if(s.ended, string_at(record, "ended"));
  set_if(s.flow, flow_from_argv(record));
  if (const auto it = record.find("exit_status"); it != record.end() && it->is_number_integer()) {
    s.exit_status = it->get<int>();
  }
  const OrderedJson& install = member_object(record, "installation");
  auto version = string_at(install, "version");
  version = version ? version : string_at(install, "librelane_version");
  if (version) {
    s.librelane_version = *version;
    s.version_source = "hefesto-run.json";
  }
  const OrderedJson& pdk = member_object(record, "pdk");
  set_if(s.pdk, string_at(pdk, "variant"));
  set_if(s.scl, string_at(pdk, "scl"));
  auto commit = string_at(pdk, "store_commit");
  set_if(s.pdk_commit, commit ? commit : string_at(pdk, "commit"));
}

void apply_resolved(const OrderedJson& resolved, RunResults& run) {
  RunSummary& s = run.summary;
  set_if(s.design, string_at(resolved, "DESIGN_NAME"));
  if (s.pdk == kUnknown) {
    set_if(s.pdk, string_at(resolved, "PDK"));
  }
  if (s.scl == kUnknown) {
    set_if(s.scl, string_at(resolved, "STD_CELL_LIBRARY"));
  }
  const OrderedJson& meta = member_object(resolved, "meta");
  if (s.librelane_version == kUnknown) {
    if (const auto version = string_at(meta, "librelane_version")) {
      s.librelane_version = *version;
      s.version_source = "resolved.json";
    }
  }
  if (s.flow == kUnknown) {
    set_if(s.flow, string_at(meta, "flow"));
  }
  for (const auto& [key, value] : resolved.items()) {
    run.config.emplace_back(key, value.dump());
  }
}

bool all_digits(std::string_view text) noexcept {
  return !text.empty() && std::all_of(text.begin(), text.end(), [](char c) { return c >= '0' && c <= '9'; });
}

std::vector<std::string> file_names(platform::FileSystem& files, const platform::Path& dir) {
  std::vector<std::string> out;
  auto listed = files.list(dir);
  if (listed.ok()) {
    for (const platform::Path& p : listed.value()) {
      out.push_back(p.filename().string());
    }
  }
  return out;
}

bool contains(const std::vector<std::string>& names, std::string_view name) {
  return std::find(names.begin(), names.end(), name) != names.end();
}

StepStatus status_of(const std::vector<std::string>& names) {
  if (contains(names, "state_out.json")) {
    return StepStatus::finished;
  }
  return contains(names, "state_in.json") || contains(names, "config.json") ? StepStatus::started
                                                                             : StepStatus::skipped;
}

std::optional<std::string> read_small(platform::FileSystem& files, const platform::Path& path, std::size_t cap) {
  auto text = files.read_at_most(path, cap);
  return text.ok() ? std::optional{std::move(text).value()} : std::nullopt;
}

StepInfo read_step(platform::FileSystem& files, const platform::Path& dir, std::size_t ordinal, std::string slug,
                   RunResults& run) {
  StepInfo step;
  step.ordinal = ordinal;
  step.dir = dir.filename().string();
  step.slug = std::move(slug);
  const auto names = file_names(files, dir);
  step.status = status_of(names);
  step.has_log = contains(names, step.slug + ".log");
  if (contains(names, "runtime.txt")) {
    if (auto text = read_small(files, dir / "runtime.txt", 256)) {
      step.runtime = std::string{reports::detail::trim(*text)};
      step.runtime_ms = parse_runtime(*step.runtime);
    }
  }
  // OpenROAD.DetailedRouting writes <design>.drc in the step directory itself, not under reports/.
  for (const std::string& name : names) {
    if (name.ends_with(".drc")) {
      run.reports.push_back(ReportRef{reports::ReportKind::openroad_drc, dir / name, step.dir});
    }
  }
  if (contains(names, "reports")) {
    step.reports = file_names(files, dir / "reports");
    for (const std::string& report : step.reports) {
      if (const auto kind = reports::report_kind_of(report)) {
        run.reports.push_back(ReportRef{*kind, dir / "reports" / report, step.dir});
      }
    }
  }
  return step;
}

void read_steps(platform::FileSystem& files, const std::vector<platform::Path>& children, const ResultLimits& limits,
                RunResults& run) {
  for (const platform::Path& child : children) {
    const auto parsed = parse_step_dir(child.filename().string());
    if (!parsed || !files.list(child).ok()) {
      continue;
    }
    if (run.steps.size() == limits.step_dirs) {
      run.diagnostics.push_back(limit_reached("run directory", "step directories", limits.step_dirs));
      break;
    }
    run.steps.push_back(read_step(files, child, parsed->first, parsed->second, run));
  }
  std::stable_sort(run.steps.begin(), run.steps.end(),
                   [](const StepInfo& a, const StepInfo& b) { return a.ordinal < b.ordinal; });
}

void read_metrics(platform::FileSystem& files, const ResultLimits& limits, RunResults& run) {
  const platform::Path final_metrics = run.run_dir / "final" / "metrics.json";
  std::optional<platform::Path> source;
  if (files.exists(final_metrics)) {
    source = final_metrics;
    run.metrics_source = "final/metrics.json";
  } else {
    for (auto it = run.steps.rbegin(); it != run.steps.rend() && !source; ++it) {
      if (it->status == StepStatus::finished) {
        source = run.run_dir / it->dir / "state_out.json";
        run.metrics_source = it->dir + "/state_out.json";
      }
    }
  }
  if (!source) {
    return;
  }
  const bool final_file = run.metrics_source == "final/metrics.json";
  const std::uint64_t cap = final_file ? limits.metrics_bytes : limits.run_json_bytes;
  auto text = files.read_at_most(*source, to_size(cap + 1));
  if (!text.ok()) {
    run.diagnostics.push_back(malformed_file(*source, "cannot be read"));
    return;
  }
  run.metrics = final_file ? read_metrics_json(text.value(), limits) : read_state_metrics(text.value(), limits);
  run.diagnostics.insert(run.diagnostics.end(), run.metrics.diagnostics.begin(), run.metrics.diagnostics.end());
}

std::optional<std::size_t> line_count(platform::FileSystem& files, const platform::Path& path,
                                      const ResultLimits& limits, std::vector<diag::Diagnostic>& diags) {
  if (!files.exists(path)) {
    return std::nullopt;
  }
  auto text = files.read_at_most(path, to_size(limits.log_set_bytes + 1));
  if (!text.ok()) {
    return std::nullopt;
  }
  std::string_view data = text.value();
  if (data.size() > limits.log_set_bytes) {
    diags.push_back(limit_reached(path.filename().string(), "bytes", limits.log_set_bytes));
    data = reports::detail::whole_lines(data.substr(0, limits.log_set_bytes));
  }
  const auto lines = static_cast<std::size_t>(std::count(data.begin(), data.end(), '\n'));
  return lines + (!data.empty() && data.back() != '\n' ? 1 : 0);
}

// The "+hh:mm", "-hh:mm" or "Z" zone of an ISO time, in seconds east of UTC.
std::optional<std::int64_t> zone_offset(std::string_view zone) {
  if (zone == "Z") {
    return 0;
  }
  if (zone.size() != 6 || (zone[0] != '+' && zone[0] != '-') || zone[3] != ':' || !all_digits(zone.substr(1, 2)) ||
      !all_digits(zone.substr(4, 2))) {
    return std::nullopt;
  }
  const std::int64_t offset =
      (std::stoll(std::string{zone.substr(1, 2)}) * 60 + std::stoll(std::string{zone.substr(4, 2)})) * 60;
  return zone[0] == '-' ? -offset : offset;
}

// Days since 1970-01-01 of a civil date (Howard Hinnant's days_from_civil).
std::int64_t days_from_civil(std::int64_t year, std::int64_t month, std::int64_t day) noexcept {
  const std::int64_t y = year - (month <= 2 ? 1 : 0);
  const std::int64_t era = (y >= 0 ? y : y - 399) / 400;
  const std::int64_t yoe = y - era * 400;
  const std::int64_t doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
  const std::int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

// "2026-11-06T14:03:09+01:00" (or "Z", optional fraction) in seconds since 1970.
std::optional<std::int64_t> iso_seconds(std::string_view text) {
  if (text.size() < 20 || text[4] != '-' || text[7] != '-' || text[10] != 'T' || text[13] != ':' ||
      text[16] != ':') {
    return std::nullopt;
  }
  const std::array<std::pair<std::size_t, std::size_t>, 6> fields = {{{0, 4}, {5, 2}, {8, 2}, {11, 2}, {14, 2}, {17, 2}}};
  std::array<std::int64_t, 6> v{};
  for (std::size_t i = 0; i < fields.size(); ++i) {
    const std::string_view part = text.substr(fields[i].first, fields[i].second);
    if (!all_digits(part)) {
      return std::nullopt;
    }
    v[i] = std::stoll(std::string{part});
  }
  std::size_t pos = 19;
  while (pos < text.size() && (text[pos] == '.' || (text[pos] >= '0' && text[pos] <= '9'))) {
    ++pos;
  }
  const auto offset = zone_offset(text.substr(pos));
  if (!offset) {
    return std::nullopt;
  }
  return days_from_civil(v[0], v[1], v[2]) * 86400 + v[3] * 3600 + v[4] * 60 + v[5] - *offset;
}

void set_duration(RunResults& run) {
  RunSummary& s = run.summary;
  const auto start = iso_seconds(s.started);
  const auto end = iso_seconds(s.ended);
  if (start && end && *end >= *start) {
    s.duration = format_runtime((*end - *start) * 1000);
    return;
  }
  std::int64_t total = 0;
  bool any = false;
  for (const StepInfo& step : run.steps) {
    if (step.runtime_ms) {
      total += *step.runtime_ms;
      any = true;
    }
  }
  if (any) {
    s.duration = format_runtime(total);
  }
}

void read_label(platform::FileSystem& files, const ResultLimits& limits, RunResults& run) {
  const platform::Path design_json = run.run_dir.parent_path().parent_path() / ".hefesto" / "digital.json";
  std::vector<diag::Diagnostic> ignored;  // the gate reader reports a malformed digital.json
  const auto json = read_json_object(files, design_json, limits, ignored);
  if (!json) {
    return;
  }
  set_if(run.summary.label, string_at(member_object(*json, "labels"), run.summary.tag));
}

}  // namespace

std::string_view step_status_name(StepStatus status) noexcept {
  switch (status) {
    case StepStatus::started:
      return "started";
    case StepStatus::finished:
      return "finished";
    case StepStatus::skipped:
      return "skipped";
  }
  return "skipped";
}

std::optional<std::pair<std::size_t, std::string>> parse_step_dir(std::string_view name) {
  const std::size_t dash = name.find('-');
  if (dash == std::string_view::npos || dash == 0 || dash > 6 || dash + 1 >= name.size()) {
    return std::nullopt;
  }
  const std::string_view number = name.substr(0, dash);
  if (!all_digits(number)) {
    return std::nullopt;
  }
  const std::size_t ordinal = std::stoul(std::string{number});
  return std::pair{ordinal, std::string{name.substr(dash + 1)}};
}

std::optional<std::int64_t> parse_runtime(std::string_view text) {
  const std::size_t c1 = text.find(':');
  const std::size_t c2 = c1 == std::string_view::npos ? c1 : text.find(':', c1 + 1);
  if (c2 == std::string_view::npos) {
    return std::nullopt;
  }
  const std::string_view hours = text.substr(0, c1);
  const std::string_view minutes = text.substr(c1 + 1, c2 - c1 - 1);
  std::string_view seconds = text.substr(c2 + 1);
  std::string_view millis = "0";
  if (const std::size_t dot = seconds.find('.'); dot != std::string_view::npos) {
    millis = seconds.substr(dot + 1);
    seconds = seconds.substr(0, dot);
  }
  // At most 6 hour digits: the run duration sums up to 10,000 step runtimes without overflow.
  const bool shapes = all_digits(hours) && hours.size() <= 6 && minutes.size() == 2 && all_digits(minutes) &&
                      seconds.size() == 2 && all_digits(seconds) && all_digits(millis) && millis.size() <= 3;
  if (!shapes) {
    return std::nullopt;
  }
  std::int64_t ms = std::stoll(std::string{millis});
  for (std::size_t i = millis.size(); i < 3; ++i) {
    ms *= 10;
  }
  return ((std::stoll(std::string{hours}) * 60 + std::stoll(std::string{minutes})) * 60 +
          std::stoll(std::string{seconds})) * 1000 + ms;
}

std::string format_runtime(std::int64_t ms) {
  std::array<char, 64> buffer{};
  std::snprintf(buffer.data(), buffer.size(), "%lld:%02lld:%02lld.%03lld", static_cast<long long>(ms / 3'600'000),
                static_cast<long long>(ms / 60'000 % 60), static_cast<long long>(ms / 1000 % 60),
                static_cast<long long>(ms % 1000));
  return std::string{buffer.data()};
}

namespace {

// A run started outside Hefesto has no recorded status: its folder decides,
// as for a re-attached run without an exit status (Q-DIGITAL-73, -67).
std::string_view status_from_folder(platform::FileSystem& files, const platform::Path& run_dir) {
  run::RunDirSnapshot snapshot;
  snapshot.has_final_metrics = files.exists(run_dir / "final" / "metrics.json");
  const auto errors = files.size(run_dir / "error.log");
  snapshot.error_log_bytes = errors.ok() ? errors.value() : 0;
  return run::status_name(run::classify(std::nullopt, snapshot, false));
}

}  // namespace

diag::Outcome<RunResults> read_results(platform::FileSystem& files, const platform::Path& run_dir,
                                       const ResultLimits& limits, const GateSet* gates) {
  auto children = files.list(run_dir);
  if (!children.ok()) {
    return diag::make(codes::kMalformedReport, run_dir.generic_string() + " is not a readable run directory.");
  }
  RunResults run;
  run.run_dir = run_dir;
  run.summary.tag = run_dir.filename().string();
  if (const auto record = read_json_object(files, run_dir / "hefesto-run.json", limits, run.diagnostics)) {
    apply_record(*record, run.summary);
  }
  if (const auto resolved = read_json_object(files, run_dir / "resolved.json", limits, run.diagnostics)) {
    apply_resolved(*resolved, run);
  }
  run.summary.has_final = files.list(run_dir / "final").ok();
  read_steps(files, children.value(), limits, run);
  read_metrics(files, limits, run);
  run.summary.warning_lines = line_count(files, run_dir / "warning.log", limits, run.diagnostics);
  run.summary.error_lines = line_count(files, run_dir / "error.log", limits, run.diagnostics);
  read_label(files, limits, run);
  set_duration(run);
  if (!run.summary.has_record) {
    run.summary.status = std::string{status_from_folder(files, run_dir)};
  }
  run.gates = evaluate_gates(run.metrics, gates != nullptr ? *gates : default_gates());
  return run;
}

RunActions run_actions(HostPlatform platform) noexcept {
  RunActions actions;
  const bool desktop = platform == HostPlatform::desktop;
  actions.rerun = desktop;
  actions.remove = desktop;
  actions.import_block = desktop;
  return actions;
}

std::vector<HistoryPoint> metric_history(platform::FileSystem& files, const RunResults& run, std::string_view metric,
                                         const ResultLimits& limits) {
  std::vector<HistoryPoint> out;
  for (const StepInfo& step : run.steps) {
    if (step.status != StepStatus::finished) {
      continue;
    }
    const auto text =
        files.read_at_most(run.run_dir / step.dir / "state_out.json", to_size(limits.run_json_bytes + 1));
    if (!text.ok()) {
      continue;
    }
    const Metrics metrics = read_state_metrics(text.value(), limits);
    if (const Metric* m = metrics.find(metric)) {
      out.push_back(HistoryPoint{step.ordinal, step.dir, m->text});
    }
  }
  return out;
}

}  // namespace hefesto::digital::results
