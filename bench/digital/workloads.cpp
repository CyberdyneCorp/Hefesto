// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The in-process workloads of hefesto-bench-digital (workloads.hpp).
//
// Owner: PERF.

#include "workloads.hpp"

#include <sys/resource.h>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>
#include <utility>

#include "hefesto/digital/block/store/store.hpp"
#include "hefesto/digital/reports/mapping.hpp"
#include "hefesto/digital/reports/reports.hpp"
#include "hefesto/digital/results/log.hpp"
#include "hefesto/digital/results/metrics.hpp"
#include "hefesto/digital/run/runs.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::bench_digital {

namespace {

using nlohmann::json;
using Clock = std::chrono::steady_clock;

double seconds_since(Clock::time_point start) {
  return std::chrono::duration<double>(Clock::now() - start).count();
}

std::string read_file(const std::string& path) {
  std::ifstream in{path, std::ios::binary};
  std::ostringstream text;
  text << in.rdbuf();
  return text.str();
}

/// What one timed run produced: the item count and the diagnostics.
struct RunResult {
  std::uint64_t items = 0;
  std::size_t diagnostics = 0;
  bool truncated = false;
};

/// Runs `op` `repeat` times; the report of the last run plus the times.
json repeated(int repeat, const std::function<RunResult()>& op) {
  std::vector<double> runs;
  RunResult last;
  for (int i = 0; i < std::max(1, repeat); ++i) {
    const auto start = Clock::now();
    last = op();
    runs.push_back(seconds_since(start));
  }
  json j;
  j["seconds"] = timing(std::move(runs));
  j["items"] = last.items;
  j["diagnostics"] = last.diagnostics;
  j["truncated"] = last.truncated;
  return j;
}

RunResult report_result(const digital::reports::Report& r) {
  return {r.violations.size(), r.diagnostics.size(), r.truncated};
}

json metrics_workload(const Options& o) {
  const std::string text = read_file(o.input);
  json j = repeated(o.repeat, [&] {
    const auto m = digital::results::read_metrics_json(text);
    return RunResult{m.items.size(), m.diagnostics.size(), m.truncated};
  });
  j["input_bytes"] = text.size();
  return j;
}

json magic_drc_workload(const Options& o) {
  const std::string text = read_file(o.input);
  json j = repeated(o.repeat, [&] { return report_result(digital::reports::read_magic_drc(text)); });
  j["input_bytes"] = text.size();
  return j;
}

json antenna_workload(const Options& o) {
  const std::string text = read_file(o.input);
  json j = repeated(o.repeat, [&] { return report_result(digital::reports::read_antenna(text)); });
  j["input_bytes"] = text.size();
  return j;
}

/// Opening the log and its first page (100 lines), as the log viewer does;
/// one run per process, so the peak resident set above the baseline is the
/// viewer's.
json log_workload(const Options& o) {
  const std::uint64_t baseline = peak_rss_bytes();
  const auto start = Clock::now();
  auto source = digital::results::open_file_range(platform::Path{o.input});
  if (!source.ok()) {
    return json{{"error", source.error().code + ": " + source.error().text}};
  }
  auto view = digital::results::LogView::open(std::move(source.value()));
  if (!view.ok()) {
    return json{{"error", view.error().code + ": " + view.error().text}};
  }
  auto page = view.value().page(0, 100);
  const double first_page = seconds_since(start);
  json j;
  j["seconds"] = timing({first_page});
  j["items"] = page.ok() ? page.value().size() : 0;
  j["lines"] = view.value().line_count();
  j["paged"] = view.value().paged();
  j["view_bytes"] = view.value().memory_bytes();
  j["baseline_rss_bytes"] = baseline;
  j["peak_above_baseline_bytes"] = peak_rss_bytes() - baseline;
  return j;
}

json mapping_workload(const Options& o) {
  const auto report = digital::reports::read_magic_drc(read_file(o.input));
  const digital::reports::InternalScale scale{};  // sky130: 10 nm per internal unit
  json j = repeated(o.repeat, [&] {
    const auto mapped = digital::reports::map_violations(report, scale);
    return RunResult{mapped.items.size(), mapped.diagnostics.size(), false};
  });
  j["violations"] = report.violations.size();
  return j;
}

json runs_workload(const Options& o) {
  platform::LocalFileSystem fs;
  return repeated(o.repeat, [&] {
    const auto listed = digital::run::list_runs(fs, platform::Path{o.input});
    return listed.ok() ? RunResult{listed.value().size(), 0, false} : RunResult{0, 1, false};
  });
}

/// Project open, index only (design D6): a fresh editor per run.
json project_open_workload(const Options& o) {
  return repeated(o.repeat, [&] {
    editor::EditorState editor;
    const auto notes = digital::open_project_blocks(editor, platform::Path{o.input});
    return RunResult{digital::block_store(editor).names().size(), notes.size(), false};
  });
}

}  // namespace

std::uint64_t peak_rss_bytes() {
  rusage usage{};
  (void)getrusage(RUSAGE_SELF, &usage);
#if defined(__APPLE__)
  return static_cast<std::uint64_t>(usage.ru_maxrss);  // bytes
#else
  return static_cast<std::uint64_t>(usage.ru_maxrss) * 1024U;  // kilobytes
#endif
}

json timing(std::vector<double> runs) {
  json j;
  j["runs"] = runs;
  std::sort(runs.begin(), runs.end());
  j["min"] = runs.empty() ? 0.0 : runs.front();
  j["median"] = runs.empty() ? 0.0 : runs[runs.size() / 2];
  return j;
}

json run_workload(const Options& options) {
  static const std::map<std::string, std::function<json(const Options&)>, std::less<>> table{
      {"metrics", metrics_workload}, {"magic-drc", magic_drc_workload},
      {"antenna", antenna_workload}, {"log", log_workload},
      {"mapping", mapping_workload}, {"runs", runs_workload},
      {"project-open", project_open_workload}, {"watch", watch_run}};
  const auto it = table.find(options.workload);
  if (it == table.end()) {
    return json{{"workload", options.workload}, {"error", "unknown workload"}};
  }
  json j = it->second(options);
  j["workload"] = options.workload;
  j["input"] = options.input;
  j["peak_rss_bytes"] = peak_rss_bytes();
  return j;
}

}  // namespace hefesto::bench_digital
