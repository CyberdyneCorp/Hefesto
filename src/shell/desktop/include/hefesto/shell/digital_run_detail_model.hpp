// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Runs window's Logs, Violations and Compare tabs (board
// docs/design/mockups/DigitalResults.dc.html pins 3-5; openspec/changes/
// m10-digital-flow task 13.3, design D11, D13, D14; capability
// digital-flow-results, requirements "Logs", "Report viewers", "Mapping
// results to layout" and "Run comparison"):
//
//   - DigitalRunLogModel: the run's logs (flow.log and the step logs), one
//     opened on the job host (results::LogView: whole below the paged
//     threshold, a line index above it), shown a page of kPageLines at a
//     time; severity filters (info, ▲ warning, ■ error, from the run's
//     warning.log and error.log) and a text filter turn the page into the
//     next matches; follow mode re-reads the end of a growing log and keeps
//     the last page shown.
//   - DigitalViolationsModel: the run's reports, one read and mapped on the
//     job host; categories in first-appearance order with counts and a
//     visibility check; the list of the visible violations; next and
//     previous step over the located visible ones (wrapping); zoom_line()
//     is the `box values …i; findbox zoom` line that centres the canvas on
//     the selected violation (run through the window's script action, so it
//     is echoed and logged).
//   - DigitalCompareModel: two or more runs of the design, a baseline, the
//     metric table with each run's delta (changed rows only on request),
//     the configuration and environment differences; the layout comparison
//     is disabled with the M10 notice (Q-DIGITAL-29).
//
// Toolkit-free and unit-tested. Owner: SHELL.

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/shell/digital_flow_service.hpp"
#include "hefesto/shell/digital_job_host.hpp"

namespace hefesto::shell::digital {

/// "  12 ▲ text": the line number right-aligned to `width` digits, the level's shape, the text.
[[nodiscard]] std::string log_line_text(const LogLineView& line, std::size_t width);

class DigitalRunLogModel {
 public:
  static constexpr std::size_t kPageLines = 200;

  DigitalRunLogModel(FlowResultsService& service, DigitalJobHost& host);
  /// Cancels and waits for a running open.
  ~DigitalRunLogModel();
  DigitalRunLogModel(const DigitalRunLogModel&) = delete;
  DigitalRunLogModel& operator=(const DigitalRunLogModel&) = delete;

  /// The run whose logs are listed (closes the open log).
  void set_run(const RunHandle& run);
  [[nodiscard]] const std::vector<std::string>& logs() const noexcept { return logs_; }
  /// Opens one of logs() on the job host; false when unknown or busy.
  bool open(const std::string& name);
  [[nodiscard]] bool loading() const noexcept { return loading_; }
  [[nodiscard]] const std::string& opened() const noexcept { return opened_; }

  /// Shows or hides a level (all shown at first).
  void set_level(LogLevel level, bool shown);
  [[nodiscard]] bool level_shown(LogLevel level) const;
  void set_text_filter(std::string text);
  [[nodiscard]] bool filtered() const;

  void first_page();
  bool next_page();
  bool previous_page();
  void last_page();

  /// Follow mode: refresh() reads what the log grew by and shows the end.
  void set_follow(bool follow);
  [[nodiscard]] bool following() const noexcept { return follow_; }
  /// Once per frame while the tab is shown (follow mode only).
  void refresh();

  [[nodiscard]] std::vector<std::string> lines() const;
  /// "Lines 201–400 of 12 345 · paged", "37 matching lines from line 1", "Loading flow.log…".
  [[nodiscard]] std::string position_text() const;
  [[nodiscard]] std::vector<std::string> finding_lines() const;

 private:
  void show_page();
  [[nodiscard]] std::vector<LogLevel> levels() const;

  FlowResultsService& service_;
  DigitalJobHost& host_;
  std::optional<RunHandle> run_;
  std::vector<std::string> logs_;
  std::string opened_;
  bool loading_ = false;
  std::unique_ptr<RunLog> log_;
  std::vector<Finding> findings_;
  bool shown_[3] = {true, true, true};
  std::string text_;
  bool follow_ = false;
  std::uint64_t first_ = 0;               // the page's first line (0-based)
  std::vector<std::uint64_t> previous_;   // earlier page starts (filtered paging)
  std::vector<LogLineView> page_;
};

struct ViolationCategoryRow {
  std::string category;
  std::size_t count = 0;
  bool visible = true;
};

struct ViolationRow {
  std::size_t index = 0;  // in the report
  std::string category;
  std::string text;
  bool located = false;
  bool selected = false;
};

class DigitalViolationsModel {
 public:
  DigitalViolationsModel(FlowResultsService& service, DigitalJobHost& host);
  ~DigitalViolationsModel();
  DigitalViolationsModel(const DigitalViolationsModel&) = delete;
  DigitalViolationsModel& operator=(const DigitalViolationsModel&) = delete;

  void set_run(const RunHandle& run);
  [[nodiscard]] const std::vector<ReportRow>& reports() const noexcept { return reports_; }
  /// Reads and maps report `index` on the job host; false when unknown or busy.
  bool load(std::size_t index);
  [[nodiscard]] bool loading() const noexcept { return loading_; }

  [[nodiscard]] std::vector<ViolationCategoryRow> categories() const;
  /// Shows or hides a category; false for an unknown one.
  bool set_visible(const std::string& category, bool visible);
  /// The visible violations in report order.
  [[nodiscard]] std::vector<ViolationRow> rows() const;
  /// Selects a violation by its report index.
  void select(std::size_t index);
  /// The next / previous located visible violation, wrapping; false when none.
  bool next();
  bool previous();
  [[nodiscard]] const std::optional<std::size_t>& selected() const noexcept { return selected_; }
  /// The selected violation's zoom line; "" when it has no location.
  [[nodiscard]] std::string zoom_line() const;
  /// "▲ 12 violations in 3 categories · 2 without a location".
  [[nodiscard]] std::string summary_line() const;
  [[nodiscard]] std::vector<std::string> finding_lines() const;

 private:
  [[nodiscard]] bool steppable(std::size_t index) const;
  bool step(bool forward);

  FlowResultsService& service_;
  DigitalJobHost& host_;
  std::vector<ReportRow> reports_;
  bool loading_ = false;
  ViolationReport report_;
  std::vector<std::string> hidden_;
  std::optional<std::size_t> selected_;
};

/// The `box values …; findbox zoom` line of an area in internal units.
[[nodiscard]] std::string zoom_line_of(const ViolationArea& area);

class DigitalCompareModel {
 public:
  DigitalCompareModel(FlowResultsService& service, DigitalJobHost& host);
  ~DigitalCompareModel();
  DigitalCompareModel(const DigitalCompareModel&) = delete;
  DigitalCompareModel& operator=(const DigitalCompareModel&) = delete;

  /// The design and its run tags (newest first); clears the choice.
  void set_runs(const std::string& design_dir, std::vector<std::string> tags);
  [[nodiscard]] const std::vector<std::string>& tags() const noexcept { return tags_; }
  /// Adds or removes a run from the comparison (the first chosen is the baseline).
  bool toggle(const std::string& tag);
  [[nodiscard]] const std::vector<std::string>& chosen() const noexcept { return chosen_; }
  bool set_baseline(const std::string& tag);
  [[nodiscard]] bool can_compare() const { return chosen_.size() >= 2 && !loading_; }
  /// Compares on the job host; false when fewer than two runs or busy.
  bool compare();
  [[nodiscard]] bool loading() const noexcept { return loading_; }

  void set_changed_only(bool changed_only) { changed_only_ = changed_only; }
  /// "Metric", then one column per run, the baseline marked "★ ".
  [[nodiscard]] std::vector<std::string> header() const;
  /// Per row: the metric, then per run "value" (baseline) or "value  Δ delta".
  [[nodiscard]] std::vector<std::vector<std::string>> rows() const;
  [[nodiscard]] std::vector<std::string> difference_lines() const;
  /// Q-DIGITAL-29: the layout comparison is not offered in M10.
  [[nodiscard]] bool layout_enabled() const;
  [[nodiscard]] std::string layout_note() const;

 private:
  FlowResultsService& service_;
  DigitalJobHost& host_;
  std::string design_dir_;
  std::vector<std::string> tags_;
  std::vector<std::string> chosen_;
  bool loading_ = false;
  bool changed_only_ = false;
  std::optional<ComparisonView> view_;
};

}  // namespace hefesto::shell::digital
