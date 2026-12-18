// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scripted FlowConfigService, FlowRunService and FlowResultsService for the
// digital-flow run screens' view-model tests: canned answers, and every
// call that writes or starts something recorded, so a test can show for
// example that no process starts before consent.
//
// Owner: SHELL (openspec/changes/m10-digital-flow tasks 10.2-10.4, 13.2).

#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/shell/digital_flow_service.hpp"

namespace hefesto::shell::digital::test {

class FakeFlowConfigService final : public FlowConfigService {
 public:
  std::vector<FlowDesign> designs;
  ConfigSnapshot doc;
  bool open_fails = false;
  std::vector<CatalogueEntry> entries;
  std::vector<std::pair<std::string, std::string>> set_calls;
  int saves = 0;
  std::vector<NewDesignRequest> created;
  std::set<std::string> refuse_keys;  // set_value refuses these (DIGITAL-CONFIG-003)

  std::vector<FlowDesign> list_designs() override { return designs; }
  std::optional<ConfigSnapshot> open_config(const std::string&, const std::string& file,
                                            std::vector<Finding>& findings) override {
    if (open_fails) {
      findings.push_back(Finding{"DIGITAL-CONFIG-001", Severity::error, "cannot parse " + file});
      return std::nullopt;
    }
    return doc;
  }
  std::vector<CatalogueEntry> catalogue(const std::string&) override { return entries; }
  ServiceResult set_value(const std::string& key, const std::string& value) override {
    set_calls.emplace_back(key, value);
    if (refuse_keys.count(key) != 0) return ServiceResult{false, {Finding{"DIGITAL-CONFIG-003", Severity::error, key}}};
    return {};
  }
  ServiceResult save() override {
    ++saves;
    return {};
  }
  ServiceResult new_design(const NewDesignRequest& request) override {
    created.push_back(request);
    designs.push_back(FlowDesign{request.name, request.parent_dir + "/" + request.name,
                                 {request.parent_dir + "/" + request.name + "/config.json"}, {}, std::nullopt, false});
    return {};
  }
};

class FakeFlowRunService final : public FlowRunService {
 public:
  std::vector<Installation> installs;
  std::vector<PdkOption> pdk_list;
  std::vector<std::string> step_list;
  std::set<std::string> consented;  // "<version>|<design dir>"
  std::vector<LaunchRequest> starts;  // every start(): a process would have started
  std::vector<std::pair<std::string, std::string>> confirmations;
  std::vector<RunSignal> signals;
  std::vector<RunHandle> cancelled_marks;
  std::vector<RunHandle> detached;
  std::optional<RunHandle> live;  // reattach answer
  std::map<std::string, Installation> versions;  // query_version answers

  // The watcher's script: poll() returns these in turn, then the last one.
  std::mutex mutex;
  std::vector<RunSnapshot> script;
  std::size_t polled = 0;

  std::vector<Installation> installations() override { return installs; }
  std::vector<std::string> tested_versions() override { return {"3.0.17"}; }
  Installation query_version(const std::string& id) override { return versions.at(id); }
  void confirm_untested(const std::string& id, const std::string& version) override {
    confirmations.emplace_back(id, version);
  }
  std::vector<PdkOption> pdks() override { return pdk_list; }
  std::vector<std::string> steps(const std::string&) override { return step_list; }
  LaunchPreview preview(const LaunchRequest& r) override {
    LaunchPreview p;
    p.argv = {"/opt/ll/bin/librelane", "--manual-pdk", "--pdk-root", "/home/u/.hefesto/pdks", "--pdk", r.pdk,
              "--scl", r.scl, "--run-tag", "RUN_2026-11-06_14-03-09"};
    if (!r.from_step.empty()) p.argv.insert(p.argv.end(), {"--from", r.from_step});
    if (!r.to_step.empty()) p.argv.insert(p.argv.end(), {"--to", r.to_step});
    if (r.jobs > 0) p.argv.insert(p.argv.end(), {"-j", std::to_string(r.jobs)});
    p.argv.push_back(r.design_dir + "/" + r.config_file);
    p.working_dir = r.design_dir;
    p.tag = "RUN_2026-11-06_14-03-09";
    if (r.pdk.empty()) p.findings.push_back(Finding{"DIGITAL-RUN-025", Severity::error, "no enabled PDK version"});
    return p;
  }
  ConsentFacts consent_facts(const LaunchRequest& r) override {
    ConsentFacts f;
    f.executable = "/opt/ll/bin/librelane";
    f.version = version_of(r.installation);
    f.design_dir = r.design_dir;
    f.argv = preview(r).argv;
    return f;
  }
  bool has_consent(const LaunchRequest& r) override { return consented.count(key(r)) != 0; }
  void record_consent(const LaunchRequest& r) override { consented.insert(key(r)); }
  std::optional<RunHandle> start(const LaunchRequest& r, std::vector<Finding>&) override {
    starts.push_back(r);
    return RunHandle{r.design_dir, "RUN_2026-11-06_14-03-09"};
  }
  RunSnapshot poll(const RunHandle&) override {
    const std::lock_guard lock(mutex);
    if (script.empty()) return RunSnapshot{};
    const std::size_t i = polled < script.size() ? polled : script.size() - 1;
    ++polled;
    return script[i];
  }
  ServiceResult signal(const RunHandle&, RunSignal s) override {
    signals.push_back(s);
    return {};
  }
  void mark_cancelled(const RunHandle& run) override { cancelled_marks.push_back(run); }
  std::optional<RunHandle> reattach(const std::string&) override { return live; }
  void detach(const RunHandle& run) override { detached.push_back(run); }

 private:
  std::string version_of(const std::string& id) const {
    for (const Installation& i : installs) {
      if (i.id == id) return i.version;
    }
    return {};
  }
  std::string key(const LaunchRequest& r) const { return version_of(r.installation) + "|" + r.design_dir; }
};

/// An in-memory log: lines with their levels; `grow` lines appear on follow().
class FakeRunLog final : public RunLog {
 public:
  std::vector<LogLineView> lines;
  std::vector<LogLineView> grow;
  bool is_paged = false;

  std::uint64_t line_count() override { return lines.size(); }
  bool paged() const override { return is_paged; }
  std::vector<LogLineView> page(std::uint64_t first, std::size_t count) override {
    std::vector<LogLineView> out;
    for (std::uint64_t i = first; i < lines.size() && out.size() < count; ++i) out.push_back(lines[i]);
    return out;
  }
  std::vector<LogLineView> find(const std::vector<LogLevel>& levels, const std::string& text, std::uint64_t from,
                                std::size_t max) override {
    std::vector<LogLineView> out;
    for (std::uint64_t i = from; i < lines.size() && out.size() < max; ++i) {
      const LogLineView& l = lines[i];
      const bool level = levels.empty() || std::find(levels.begin(), levels.end(), l.level) != levels.end();
      if (level && l.text.find(text) != std::string::npos) out.push_back(l);
    }
    return out;
  }
  std::uint64_t follow() override {
    for (LogLineView& l : grow) lines.push_back(std::move(l));
    grow.clear();
    return lines.size();
  }
};

/// `n` numbered lines; every 10th a warning, every 25th an error.
inline std::vector<LogLineView> numbered_lines(std::size_t n) {
  std::vector<LogLineView> out;
  for (std::size_t i = 1; i <= n; ++i) {
    const LogLevel level = i % 25 == 0 ? LogLevel::error : (i % 10 == 0 ? LogLevel::warning : LogLevel::info);
    out.push_back(LogLineView{i, level, "line " + std::to_string(i)});
  }
  return out;
}

class FakeFlowResultsService final : public FlowResultsService {
 public:
  std::vector<RunRow> run_rows;
  std::map<std::string, RunSummary> summaries;
  std::map<std::string, std::vector<MetricValue>> metric_sets;
  std::atomic<int> summary_calls{0};
  // Round 3: logs, reports, comparison.
  std::vector<std::string> log_names{"flow.log", "05-yosys-jsonheader/yosys-jsonheader.log"};
  std::vector<LogLineView> log_lines = numbered_lines(450);
  std::vector<LogLineView> log_growth;
  std::vector<ReportRow> report_rows;
  ViolationReport report;
  std::optional<ComparisonView> comparison;
  std::vector<std::vector<std::string>> compared;  // the tags of each compare() call

  std::vector<std::string> logs(const RunHandle&) override { return log_names; }
  std::unique_ptr<RunLog> open_log(const RunHandle&, const std::string& name, std::vector<Finding>& findings) override {
    if (name != "flow.log") {
      findings.push_back(Finding{"DIGITAL-RESULT-001", Severity::error, "cannot read " + name});
      return nullptr;
    }
    auto log = std::make_unique<FakeRunLog>();
    log->lines = log_lines;
    log->grow = log_growth;
    return log;
  }
  std::vector<ReportRow> reports(const RunHandle&) override { return report_rows; }
  ViolationReport violations(const ReportRow&) override { return report; }
  std::optional<ComparisonView> compare(const std::string&, const std::vector<std::string>& tags, std::size_t) override {
    compared.push_back(tags);
    return comparison;
  }

  std::vector<RunRow> runs(const std::string&) override { return run_rows; }
  std::optional<RunSummary> summary(const RunHandle& run) override {
    ++summary_calls;
    const auto it = summaries.find(run.tag);
    if (it == summaries.end()) return std::nullopt;
    return it->second;
  }
  std::vector<MetricValue> metrics(const RunHandle& run) override {
    const auto it = metric_sets.find(run.tag);
    return it == metric_sets.end() ? std::vector<MetricValue>{} : it->second;
  }
};

}  // namespace hefesto::shell::digital::test
