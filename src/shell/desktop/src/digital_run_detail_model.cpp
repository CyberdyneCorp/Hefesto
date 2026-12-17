// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Runs window's Logs, Violations and Compare tabs
// (digital_run_detail_model.hpp). Owner: SHELL.

#include "hefesto/shell/digital_run_detail_model.hpp"

#include <algorithm>
#include <utility>

namespace hefesto::shell::digital {

namespace {

std::size_t level_index(LogLevel level) { return static_cast<std::size_t>(level); }

std::string level_mark(LogLevel level) {
  switch (level) {
    case LogLevel::error:
      return "■";
    case LogLevel::warning:
      return "▲";
    case LogLevel::info:
      break;
  }
  return " ";
}

std::string grouped(std::uint64_t n) {
  std::string digits = std::to_string(n);
  for (std::ptrdiff_t at = static_cast<std::ptrdiff_t>(digits.size()) - 3; at > 0; at -= 3) {
    digits.insert(static_cast<std::size_t>(at), " ");
  }
  return digits;
}

/// Cancels and waits for a job a model started (destructors).
void stop(DigitalJobHost& host, bool running) {
  if (!running) return;
  (void)host.request_cancel();
  host.wait();
}

}  // namespace

std::string log_line_text(const LogLineView& line, std::size_t width) {
  std::string number = std::to_string(line.number);
  if (number.size() < width) number.insert(0, width - number.size(), ' ');
  return number + " " + level_mark(line.level) + " " + line.text;
}

// --- Logs --------------------------------------------------------------------------------------

DigitalRunLogModel::DigitalRunLogModel(FlowResultsService& service, DigitalJobHost& host)
    : service_(service), host_(host) {}

DigitalRunLogModel::~DigitalRunLogModel() { stop(host_, loading_); }

void DigitalRunLogModel::set_run(const RunHandle& run) {
  run_ = run;
  logs_ = service_.logs(run);
  opened_.clear();
  log_.reset();
  page_.clear();
  findings_.clear();
}

bool DigitalRunLogModel::open(const std::string& name) {
  if (!run_ || loading_ || host_.busy() || std::find(logs_.begin(), logs_.end(), name) == logs_.end()) return false;
  struct Result {
    std::unique_ptr<RunLog> log;
    std::vector<Finding> findings;
  };
  auto result = std::make_shared<Result>();
  FlowResultsService& service = service_;
  const RunHandle run = *run_;
  loading_ = true;
  opened_ = name;
  const bool started = host_.start(
      "Opening " + name,
      [&service, run, name, result](const ProgressSink&, const std::atomic<bool>&) {
        result->log = service.open_log(run, name, result->findings);
      },
      {},
      [this, result](bool cancelled) {
        loading_ = false;
        findings_ = std::move(result->findings);
        log_ = cancelled ? nullptr : std::move(result->log);
        first_page();
        if (follow_) last_page();
      });
  if (!started) loading_ = false;
  return started;
}

void DigitalRunLogModel::set_level(LogLevel level, bool shown) {
  shown_[level_index(level)] = shown;
  first_page();
}

bool DigitalRunLogModel::level_shown(LogLevel level) const { return shown_[level_index(level)]; }

void DigitalRunLogModel::set_text_filter(std::string text) {
  text_ = std::move(text);
  first_page();
}

bool DigitalRunLogModel::filtered() const { return !text_.empty() || !(shown_[0] && shown_[1] && shown_[2]); }

std::vector<LogLevel> DigitalRunLogModel::levels() const {
  std::vector<LogLevel> out;
  for (const LogLevel l : {LogLevel::info, LogLevel::warning, LogLevel::error}) {
    if (shown_[level_index(l)]) out.push_back(l);
  }
  return out;
}

void DigitalRunLogModel::show_page() {
  page_.clear();
  if (!log_) return;
  if (!filtered()) {
    page_ = log_->page(first_, kPageLines);
    return;
  }
  const std::vector<LogLevel> shown = levels();
  if (!shown.empty()) page_ = log_->find(shown, text_, first_, kPageLines);
}

void DigitalRunLogModel::first_page() {
  first_ = 0;
  previous_.clear();
  show_page();
}

bool DigitalRunLogModel::next_page() {
  if (!log_ || page_.size() < kPageLines) return false;
  // A filtered page continues after its last match; a plain one after its last line.
  const std::uint64_t next = filtered() ? page_.back().number : first_ + kPageLines;
  if (next >= log_->line_count()) return false;
  previous_.push_back(first_);
  first_ = next;
  show_page();
  return true;
}

bool DigitalRunLogModel::previous_page() {
  if (previous_.empty()) return false;
  first_ = previous_.back();
  previous_.pop_back();
  show_page();
  return true;
}

void DigitalRunLogModel::last_page() {
  if (!log_) return;
  if (filtered()) {
    // Filtered: re-read the current page first so matches the log gained since
    // it was shown appear, then page forward to the last page of matches.
    show_page();
    while (next_page()) {
    }
    return;
  }
  const std::uint64_t n = log_->line_count();
  const std::uint64_t last = n > kPageLines ? n - kPageLines : 0;
  if (last != first_) previous_.push_back(first_);
  first_ = last;
  show_page();
}

void DigitalRunLogModel::set_follow(bool follow) {
  follow_ = follow;
  if (follow_) last_page();
}

void DigitalRunLogModel::refresh() {
  if (!follow_ || !log_ || loading_) return;
  const std::uint64_t before = log_->line_count();
  if (log_->follow() != before || page_.empty()) last_page();
}

std::vector<std::string> DigitalRunLogModel::lines() const {
  const std::uint64_t n = log_ ? log_->line_count() : 0;
  const std::size_t width = std::to_string(n).size();
  std::vector<std::string> out;
  out.reserve(page_.size());
  for (const LogLineView& l : page_) out.push_back(log_line_text(l, width));
  return out;
}

std::string DigitalRunLogModel::position_text() const {
  if (loading_) return "Loading " + opened_ + "…";
  if (!log_) return opened_.empty() ? "Choose a log." : opened_ + " could not be read.";
  const std::string mode = log_->paged() ? " · paged" : "";
  if (filtered()) {
    return std::to_string(page_.size()) + " matching lines from line " + grouped(first_ + 1) + mode;
  }
  const std::uint64_t n = log_->line_count();
  if (page_.empty()) return "Empty log" + mode;
  return "Lines " + grouped(page_.front().number) + "–" + grouped(page_.back().number) + " of " + grouped(n) + mode;
}

std::vector<std::string> DigitalRunLogModel::finding_lines() const {
  std::vector<std::string> out;
  for (const Finding& f : findings_) out.push_back(finding_line(f));
  return out;
}

// --- Violations --------------------------------------------------------------------------------

std::string zoom_line_of(const ViolationArea& a) {
  return "box values " + std::to_string(a.x1) + "i " + std::to_string(a.y1) + "i " + std::to_string(a.x2) + "i " +
         std::to_string(a.y2) + "i; findbox zoom";
}

DigitalViolationsModel::DigitalViolationsModel(FlowResultsService& service, DigitalJobHost& host)
    : service_(service), host_(host) {}

DigitalViolationsModel::~DigitalViolationsModel() { stop(host_, loading_); }

void DigitalViolationsModel::set_run(const RunHandle& run) {
  reports_ = service_.reports(run);
  report_ = ViolationReport{};
  hidden_.clear();
  selected_.reset();
}

bool DigitalViolationsModel::load(std::size_t index) {
  if (index >= reports_.size() || loading_ || host_.busy()) return false;
  auto result = std::make_shared<ViolationReport>();
  FlowResultsService& service = service_;
  const ReportRow row = reports_[index];
  loading_ = true;
  const bool started = host_.start(
      "Reading " + row.name,
      [&service, row, result](const ProgressSink&, const std::atomic<bool>&) { *result = service.violations(row); },
      {},
      [this, result](bool cancelled) {
        loading_ = false;
        report_ = cancelled ? ViolationReport{} : std::move(*result);
        hidden_.clear();
        selected_.reset();
      });
  if (!started) loading_ = false;
  return started;
}

std::vector<ViolationCategoryRow> DigitalViolationsModel::categories() const {
  std::vector<ViolationCategoryRow> out;
  for (const auto& [category, count] : report_.categories) {
    const bool hidden = std::find(hidden_.begin(), hidden_.end(), category) != hidden_.end();
    out.push_back(ViolationCategoryRow{category, count, !hidden});
  }
  return out;
}

bool DigitalViolationsModel::set_visible(const std::string& category, bool visible) {
  const auto known = std::find_if(report_.categories.begin(), report_.categories.end(),
                                  [&category](const auto& c) { return c.first == category; });
  if (known == report_.categories.end()) return false;
  std::erase(hidden_, category);
  if (!visible) hidden_.push_back(category);
  if (selected_ && !visible && report_.items[*selected_].category == category) selected_.reset();
  return true;
}

std::vector<ViolationRow> DigitalViolationsModel::rows() const {
  std::vector<ViolationRow> out;
  for (std::size_t i = 0; i < report_.items.size(); ++i) {
    const ViolationItem& v = report_.items[i];
    if (std::find(hidden_.begin(), hidden_.end(), v.category) != hidden_.end()) continue;
    out.push_back(ViolationRow{i, v.category, v.text, v.area.has_value(), selected_ == i});
  }
  return out;
}

void DigitalViolationsModel::select(std::size_t index) {
  if (index < report_.items.size()) selected_ = index;
}

bool DigitalViolationsModel::steppable(std::size_t index) const {
  const ViolationItem& v = report_.items[index];
  return v.area.has_value() && std::find(hidden_.begin(), hidden_.end(), v.category) == hidden_.end();
}

bool DigitalViolationsModel::step(bool forward) {
  const std::size_t n = report_.items.size();
  if (n == 0) return false;
  const std::size_t start = selected_.value_or(forward ? n - 1 : 0);
  for (std::size_t k = 1; k <= n; ++k) {
    const std::size_t i = forward ? (start + k) % n : (start + n - k % n) % n;
    if (steppable(i)) {
      selected_ = i;
      return true;
    }
  }
  return false;
}

bool DigitalViolationsModel::next() { return step(true); }

bool DigitalViolationsModel::previous() { return step(false); }

std::string DigitalViolationsModel::zoom_line() const {
  if (!selected_ || !report_.items[*selected_].area) return {};
  return zoom_line_of(*report_.items[*selected_].area);
}

std::string DigitalViolationsModel::summary_line() const {
  if (loading_) return "Reading the report…";
  const std::size_t n = report_.items.size();
  const auto unlocated = static_cast<std::size_t>(
      std::count_if(report_.items.begin(), report_.items.end(), [](const ViolationItem& v) { return !v.area; }));
  std::string line = (n == 0 ? "● no violations" : "▲ " + std::to_string(n) + (n == 1 ? " violation" : " violations")) +
                     " in " + std::to_string(report_.categories.size()) +
                     (report_.categories.size() == 1 ? " category" : " categories");
  if (unlocated > 0) line += " · " + std::to_string(unlocated) + " without a location";
  return line;
}

std::vector<std::string> DigitalViolationsModel::finding_lines() const {
  std::vector<std::string> out;
  for (const Finding& f : report_.findings) out.push_back(finding_line(f));
  return out;
}

// --- Compare -----------------------------------------------------------------------------------

DigitalCompareModel::DigitalCompareModel(FlowResultsService& service, DigitalJobHost& host)
    : service_(service), host_(host) {}

DigitalCompareModel::~DigitalCompareModel() { stop(host_, loading_); }

void DigitalCompareModel::set_runs(const std::string& design_dir, std::vector<std::string> tags) {
  design_dir_ = design_dir;
  tags_ = std::move(tags);
  chosen_.clear();
  view_.reset();
}

bool DigitalCompareModel::toggle(const std::string& tag) {
  if (std::find(tags_.begin(), tags_.end(), tag) == tags_.end()) return false;
  if (std::erase(chosen_, tag) == 0) chosen_.push_back(tag);
  return true;
}

bool DigitalCompareModel::set_baseline(const std::string& tag) {
  const auto it = std::find(chosen_.begin(), chosen_.end(), tag);
  if (it == chosen_.end()) return false;
  std::rotate(chosen_.begin(), it, it + 1);
  return true;
}

bool DigitalCompareModel::compare() {
  if (!can_compare() || host_.busy()) return false;
  auto result = std::make_shared<std::optional<ComparisonView>>();
  FlowResultsService& service = service_;
  const std::string design = design_dir_;
  const std::vector<std::string> tags = chosen_;
  loading_ = true;
  const bool started = host_.start(
      "Comparing runs",
      [&service, design, tags, result](const ProgressSink&, const std::atomic<bool>&) {
        *result = service.compare(design, tags, 0);
      },
      {},
      [this, result](bool cancelled) {
        loading_ = false;
        view_ = cancelled ? std::nullopt : std::move(*result);
      });
  if (!started) loading_ = false;
  return started;
}

std::vector<std::string> DigitalCompareModel::header() const {
  std::vector<std::string> out{"Metric"};
  if (!view_) return out;
  for (std::size_t i = 0; i < view_->tags.size(); ++i) out.push_back((i == view_->baseline ? "★ " : "") + view_->tags[i]);
  return out;
}

namespace {

/// The metric, then per run "value" (baseline) or "value  Δ delta"; "–" for a missing value.
std::vector<std::string> comparison_cells(const ComparisonRow& r) {
  std::vector<std::string> row{r.metric};
  for (std::size_t i = 0; i < r.values.size(); ++i) {
    const std::string value = r.values[i].empty() ? std::string{"–"} : r.values[i];
    const std::string delta = i < r.deltas.size() ? r.deltas[i] : std::string{};
    row.push_back(delta.empty() ? value : value + "  Δ " + delta);
  }
  return row;
}

}  // namespace

std::vector<std::vector<std::string>> DigitalCompareModel::rows() const {
  std::vector<std::vector<std::string>> out;
  if (!view_) return out;
  for (const ComparisonRow& r : view_->metrics) {
    if (!changed_only_ || r.changed) out.push_back(comparison_cells(r));
  }
  return out;
}

std::vector<std::string> DigitalCompareModel::difference_lines() const {
  std::vector<std::string> out;
  if (!view_) return out;
  for (const std::string& e : view_->environment) out.push_back("◆ " + e);
  for (const std::string& c : view_->config) out.push_back(c);
  for (const Finding& f : view_->findings) out.push_back(finding_line(f));
  if (out.empty()) out.emplace_back("● same configuration and environment");
  return out;
}

bool DigitalCompareModel::layout_enabled() const { return false; }

std::string DigitalCompareModel::layout_note() const {
  if (view_ && !view_->layout_notice.empty()) return view_->layout_notice;
  return "Layout comparison is not available in this version (Q-DIGITAL-29); compare metrics and settings.";
}

}  // namespace hefesto::shell::digital
