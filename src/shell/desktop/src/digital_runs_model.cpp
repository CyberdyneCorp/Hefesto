// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Runs window's Summary and Metrics tabs (digital_runs_model.hpp). Owner: SHELL.

#include "hefesto/shell/digital_runs_model.hpp"

#include <algorithm>
#include <cctype>
#include <utility>

#include "hefesto/shell/digital_flow_launch_model.hpp"

namespace hefesto::shell::digital {

namespace {

std::string lower(std::string text) {
  std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return std::tolower(c); });
  return text;
}

std::string dimension_text(const MetricValue& m) {
  std::string out;
  for (const auto& [key, value] : m.dimensions) out += (out.empty() ? "" : " ") + key + ":" + value;
  return out;
}

}  // namespace

std::string gate_text(GateResult result) {
  switch (result) {
    case GateResult::pass:
      return "● pass";
    case GateResult::fail:
      return "■ fail";
    case GateResult::missing:
      break;
  }
  return "◆ missing";
}

std::string metric_group(const std::string& base) {
  const std::size_t sep = base.find("__");
  return sep == std::string::npos ? base : base.substr(0, sep);
}

DigitalRunsModel::DigitalRunsModel(FlowResultsService& service, DigitalJobHost& host) : service_(service), host_(host) {}

DigitalRunsModel::~DigitalRunsModel() {
  if (loading_) {
    (void)host_.request_cancel();
    host_.wait();
  }
}

void DigitalRunsModel::open(const std::string& design_dir) {
  design_dir_ = design_dir;
  runs_ = service_.runs(design_dir);
  selected_.reset();
  summary_.reset();
  metrics_.clear();
}

std::vector<RunListRow> DigitalRunsModel::runs() const {
  std::vector<RunListRow> out;
  for (const RunRow& r : runs_) {
    out.push_back(RunListRow{r.tag, run_state_mark(r.state) + " " + run_state_text(r.state), r.started, r.duration,
                             r.librelane_version, r.pdk, (r.kept ? "★ " : "") + r.label, selected_ == r.tag});
  }
  return out;
}

bool DigitalRunsModel::select(const std::string& tag) {
  if (std::none_of(runs_.begin(), runs_.end(), [&tag](const RunRow& r) { return r.tag == tag; })) return false;
  selected_ = tag;
  if (loading_) {  // the running load's result is dropped; this one follows
    queued_ = tag;
    (void)host_.request_cancel();
    return true;
  }
  auto data = std::make_shared<Loaded>();
  const RunHandle run{design_dir_, tag};
  FlowResultsService& service = service_;
  loading_ = tag;
  return host_.start(
      "Reading " + tag,
      [&service, run, data](const ProgressSink& progress, const std::atomic<bool>& cancel) {
        progress(Progress{"reading the run folder", 0, 0});
        data->summary = service.summary(run);
        if (!cancel.load()) data->metrics = service.metrics(run);
      },
      {}, [this, tag, data](bool cancelled) { loaded(tag, cancelled, *data); });
}

void DigitalRunsModel::loaded(const std::string& tag, bool cancelled, const Loaded& data) {
  loading_.reset();
  if (!cancelled && selected_ == tag) {
    summary_ = data.summary;
    metrics_ = data.metrics;
  }
  if (queued_) {
    const std::string next = *queued_;
    queued_.reset();
    (void)select(next);
  }
}

std::vector<std::string> DigitalRunsModel::summary_lines() const {
  if (!summary_) return {};
  const RunRow& r = summary_->run;
  std::vector<std::string> out{run_state_mark(r.state) + " " + run_state_text(r.state) + " · " + r.tag,
                               "Started " + r.started + " · " + r.duration,
                               "LibreLane " + r.librelane_version + " · " + r.pdk,
                               "Configuration " + summary_->config_file};
  out.push_back(summary_->final_dir.empty() ? "▲ The flow did not reach its end: no final views."
                                            : "Final views: " + summary_->final_dir);
  if (!summary_->argv.empty()) out.push_back("Command: " + argv_line(summary_->argv));
  return out;
}

std::vector<SignoffRow> DigitalRunsModel::signoff() const {
  std::vector<SignoffRow> out;
  if (!summary_) return out;
  for (const GateRow& g : summary_->gates) {
    out.push_back(SignoffRow{g.name, g.value.empty() ? "–" : g.value, g.threshold, gate_text(g.result)});
  }
  return out;
}

std::string DigitalRunsModel::signoff_line() const {
  std::size_t counts[3] = {0, 0, 0};
  if (summary_) {
    for (const GateRow& g : summary_->gates) ++counts[static_cast<std::size_t>(g.result)];
  }
  return "Sign-off: " + std::to_string(counts[0]) + " pass · " + std::to_string(counts[1]) + " fail · " +
         std::to_string(counts[2]) + " missing";
}

std::vector<std::string> DigitalRunsModel::finding_lines() const {
  std::vector<std::string> out;
  if (summary_) {
    for (const Finding& f : summary_->findings) out.push_back(finding_line(f));
  }
  return out;
}

void DigitalRunsModel::set_metric_filter(std::string text) { filter_ = lower(std::move(text)); }

std::vector<MetricRow> DigitalRunsModel::metric_rows() const {
  std::vector<MetricRow> out;
  for (const MetricValue& m : metrics_) {
    if (!filter_.empty() && lower(m.name).find(filter_) == std::string::npos) continue;
    const std::string base = m.base.empty() ? m.name : m.base;
    out.push_back(MetricRow{metric_group(base), base, dimension_text(m), m.value});
  }
  const std::vector<std::string> groups = metric_groups();
  const auto rank = [&groups](const std::string& g) { return std::find(groups.begin(), groups.end(), g) - groups.begin(); };
  std::stable_sort(out.begin(), out.end(),
                   [&rank](const MetricRow& a, const MetricRow& b) { return rank(a.group) < rank(b.group); });
  return out;
}

std::vector<std::string> DigitalRunsModel::metric_groups() const {
  std::vector<std::string> out;
  for (const MetricValue& m : metrics_) {
    const std::string g = metric_group(m.base.empty() ? m.name : m.base);
    if (std::find(out.begin(), out.end(), g) == out.end()) out.push_back(g);
  }
  return out;
}

}  // namespace hefesto::shell::digital
