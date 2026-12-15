// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Runs window's Summary and Metrics tabs (board docs/design/mockups/
// DigitalResults.dc.html pins 1-3; openspec/changes/m10-digital-flow task
// 13.2, design D10, D13, D14; capability digital-flow-results, requirements
// "Run summary", "Metrics model" and "Metric evaluation"):
//
//   - the run list of a design, newest first, with status chip, start,
//     duration, LibreLane version, PDK, label and the keep mark;
//   - selecting a run loads its summary and metrics on the DigitalJobHost
//     off the UI thread (read_results and evaluate_gates read the run
//     folder); a newer selection supersedes a load still running;
//   - Summary: the run facts, the argument vector and the sign-off table
//     (● pass, ■ fail, ◆ missing: never a pass for a missing metric);
//   - Metrics: grouped by the name's first part, the `key:value` modifiers
//     as dimension columns, values as their source text (never rounded),
//     with a filter.
//
// Toolkit-free and unit-tested. Owner: SHELL.

#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/shell/digital_flow_service.hpp"
#include "hefesto/shell/digital_job_host.hpp"

namespace hefesto::shell::digital {

struct RunListRow {
  std::string tag;
  std::string status;   // "● succeeded"
  std::string started;
  std::string duration;
  std::string version;
  std::string pdk;
  std::string label;    // "★ label" when kept
  bool selected = false;
};

struct SignoffRow {
  std::string name;
  std::string value;     // "–" when missing
  std::string threshold;
  std::string result;    // "● pass", "■ fail", "◆ missing"
};

struct MetricRow {
  std::string group;       // "design", "timing", "route"
  std::string name;        // the base name without the modifiers
  std::string dimensions;  // "corner:nom_tt_025C_1v80" ("" when none)
  std::string value;
};

/// The sign-off table's result text of a gate.
[[nodiscard]] std::string gate_text(GateResult result);
/// The group of a metric name: the text before the first "__" ("design__instance__count" -> "design").
[[nodiscard]] std::string metric_group(const std::string& base);

class DigitalRunsModel {
 public:
  DigitalRunsModel(FlowResultsService& service, DigitalJobHost& host);
  /// Cancels and waits for a running load.
  ~DigitalRunsModel();
  DigitalRunsModel(const DigitalRunsModel&) = delete;
  DigitalRunsModel& operator=(const DigitalRunsModel&) = delete;

  void open(const std::string& design_dir);
  [[nodiscard]] std::vector<RunListRow> runs() const;
  /// Selects a run and loads it on the job host; false for an unknown tag.
  bool select(const std::string& tag);
  [[nodiscard]] bool loading() const noexcept { return loading_.has_value(); }

  // --- Summary ---
  [[nodiscard]] std::vector<std::string> summary_lines() const;  // status, facts, argv
  [[nodiscard]] std::vector<SignoffRow> signoff() const;
  [[nodiscard]] std::vector<std::string> finding_lines() const;
  /// "Sign-off: 6 pass · 1 fail · 1 missing".
  [[nodiscard]] std::string signoff_line() const;

  // --- Metrics ---
  void set_metric_filter(std::string text);
  [[nodiscard]] std::vector<MetricRow> metric_rows() const;
  /// The groups in first-appearance order.
  [[nodiscard]] std::vector<std::string> metric_groups() const;

 private:
  struct Loaded {
    std::optional<RunSummary> summary;
    std::vector<MetricValue> metrics;
  };
  void loaded(const std::string& tag, bool cancelled, const Loaded& data);

  FlowResultsService& service_;
  DigitalJobHost& host_;
  std::string design_dir_;
  std::vector<RunRow> runs_;
  std::optional<std::string> selected_;
  std::optional<std::string> loading_;
  std::optional<std::string> queued_;  // selected while another load ran
  std::optional<RunSummary> summary_;
  std::vector<MetricValue> metrics_;
  std::string filter_;
};

}  // namespace hefesto::shell::digital
