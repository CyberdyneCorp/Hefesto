// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Import Block sheet's view model (digital_import_model.hpp). Owner: SHELL.

#include "hefesto/shell/digital_import_model.hpp"

#include <algorithm>
#include <array>
#include <string_view>
#include <utility>

namespace hefesto::shell::digital {

namespace {

/// What each consistency check verifies, for the ● lines of passed checks.
constexpr std::array<std::string_view, 5> kCheckNames{
    "LEF macro named like the block", "GDS top structure named like the block",
    "DEF and netlist names match the block", "GDS within the LEF macro box", "every LEF pin in the netlist views"};

const BlockCheck* find_check(const std::vector<BlockCheck>& checks, int number) {
  const auto it = std::find_if(checks.begin(), checks.end(), [number](const BlockCheck& c) { return c.check == number; });
  return it == checks.end() ? nullptr : &*it;
}

std::string check_line(const BlockCheck* failed, int number) {
  if (failed == nullptr || failed->severity == Severity::info) {
    return "● " + std::to_string(number) + " " + std::string{kCheckNames[static_cast<std::size_t>(number - 1)]};
  }
  return severity_mark(failed->severity) + " " + std::to_string(number) + " " + failed->message;
}

std::string source_words(const ImportRequest& r) {
  if (r.kind == ImportSourceKind::files) {
    std::string out;
    for (const std::string& f : r.files) out += (out.empty() ? "" : " ") + tcl_word(f);
    return out;
  }
  std::string out = tcl_word(r.path);
  if (r.kind == ImportSourceKind::macro) out += " -macro " + tcl_word(r.macro_key);
  return out;
}

std::string job_label(const ImportRequest& r) {
  if (!r.name.empty()) return "Importing " + r.name;
  if (r.kind == ImportSourceKind::macro && !r.macro_key.empty()) return "Importing " + r.macro_key;
  return "Importing block";
}

}  // namespace

std::string desktop_only_import_text() {
  return finding_line({"DIGITAL-BLOCK-011", Severity::info,
                       "Importing and updating blocks is available only in the desktop app."});
}

const std::vector<std::string>& view_choices() {
  static const std::vector<std::string> kChoices{"gds",  "lef", "def", "odb", "mag",  "nl",     "pnl",     "vh",  "spice",
                                                 "cdl",  "lib", "spef", "sdf", "sdc", "json_h", "metrics", "skip"};
  return kChoices;
}

DigitalImportModel::DigitalImportModel(DigitalBlockService& service, DigitalJobHost& host, bool ipad)
    : service_(service), host_(host), ipad_(ipad) {}

DigitalImportModel::~DigitalImportModel() {
  if (phase_ != ImportPhase::planning) return;
  host_.request_cancel();
  host_.wait();
}

void DigitalImportModel::set_source(ImportSourceKind kind) { request_.kind = kind; }
void DigitalImportModel::set_path(std::string path) { request_.path = std::move(path); }
void DigitalImportModel::set_macro_key(std::string key) { request_.macro_key = std::move(key); }
void DigitalImportModel::set_files(std::vector<std::string> files) { request_.files = std::move(files); }
void DigitalImportModel::set_name(std::string name) { request_.name = std::move(name); }
void DigitalImportModel::choose_lef_macro(std::string macro) { request_.lef_macro = std::move(macro); }

std::string DigitalImportModel::command() const {
  std::string line = "block import " + source_words(request_);
  for (const auto& [file, view] : request_.view_overrides) line += " -view " + tcl_word(file) + " " + tcl_word(view);
  if (!request_.name.empty()) line += " -name " + tcl_word(request_.name);
  return line;
}

bool DigitalImportModel::source_complete() const {
  switch (request_.kind) {
    case ImportSourceKind::run_final:
      return !request_.path.empty();
    case ImportSourceKind::macro:
      return !request_.path.empty() && !request_.macro_key.empty();
    case ImportSourceKind::files:
      break;
  }
  return !request_.files.empty();
}

bool DigitalImportModel::plan() {
  if (ipad_ || host_.busy() || !source_complete()) return false;
  if (phase_ != ImportPhase::planning) {
    phase_before_ = phase_;
    request_before_ = request_;
  }
  auto pending = std::make_shared<PlanOutcome>();
  pending_ = pending;
  const ImportRequest request = request_;
  DigitalBlockService& service = service_;
  const auto work = [&service, request, pending](const ProgressSink& progress, const std::atomic<bool>& cancel) {
    *pending = service.plan_import(request, progress, cancel);
  };
  const auto on_progress = [this](const Progress& p) { progress_ = p; };
  const auto on_end = [this, pending](bool cancelled) { plan_ended(cancelled, std::move(*pending)); };
  if (!host_.start(job_label(request_), work, on_progress, on_end)) return false;
  phase_ = ImportPhase::planning;
  progress_.reset();
  return true;
}

bool DigitalImportModel::correct_view(const std::string& file, const std::string& view) {
  if (ipad_ || host_.busy()) return false;
  const ImportRequest before = request_;
  auto& overrides = request_.view_overrides;
  std::erase_if(overrides, [&file](const auto& o) { return o.first == file; });
  const bool to_inferred = plan_ && std::any_of(plan_->views.begin(), plan_->views.end(), [&](const PlannedView& v) {
                             return v.file == file && v.inferred == view;
                           });
  if (!to_inferred) overrides.emplace_back(file, view);
  if (plan()) {
    request_before_ = before;
    return true;
  }
  request_ = before;
  return false;
}

bool DigitalImportModel::cancel() { return phase_ == ImportPhase::planning && host_.request_cancel(); }

void DigitalImportModel::plan_ended(bool cancelled, PlanOutcome outcome) {
  progress_.reset();
  pending_.reset();
  if (cancelled || outcome.cancelled) {
    phase_ = phase_before_;
    request_ = request_before_;
    return;
  }
  if (outcome.plan) {
    plan_ = std::move(outcome.plan);
    refusal_ = std::move(outcome.findings);
    phase_ = ImportPhase::planned;
    return;
  }
  plan_.reset();
  refusal_ = std::move(outcome.findings);
  phase_ = ImportPhase::refused;
}

std::string DigitalImportModel::progress_line() const {
  if (phase_ != ImportPhase::planning) return {};
  return progress_ ? progress_text(*progress_) : std::string{"reading the source"};
}

std::vector<ImportViewRow> DigitalImportModel::view_rows() const {
  std::vector<ImportViewRow> rows;
  if (!plan_) return rows;
  for (const PlannedView& v : plan_->views) {
    const bool corrected = std::any_of(request_.view_overrides.begin(), request_.view_overrides.end(),
                                       [&v](const auto& o) { return o.first == v.file; });
    rows.push_back({v.file, v.inferred.empty() ? "–" : v.inferred, v.view, v.corner, corrected});
  }
  return rows;
}

std::vector<std::string> DigitalImportModel::check_lines() const {
  std::vector<std::string> lines;
  if (!plan_) return lines;
  for (int n = 1; n <= 5; ++n) lines.push_back(check_line(find_check(plan_->checks, n), n));
  return lines;
}

std::optional<std::string> DigitalImportModel::abstract_only_notice() const {
  if (!plan_ || !plan_->abstract_only) return std::nullopt;
  return finding_line({"DIGITAL-BLOCK-004", Severity::warning,
                       plan_->name + " has a LEF view but no GDS: it imports abstract-only. GDS output and macro "
                                     "export are refused while it is in the written hierarchy."});
}

std::vector<std::string> DigitalImportModel::finding_lines() const {
  std::vector<std::string> lines;
  if (auto notice = abstract_only_notice()) lines.push_back(std::move(*notice));
  const std::vector<Finding>& findings = plan_ ? plan_->findings : refusal_;
  for (const Finding& f : findings) {
    if (f.code != "DIGITAL-BLOCK-004") lines.push_back(finding_line(f));
  }
  return lines;
}

std::vector<std::string> DigitalImportModel::lef_macro_choices() const {
  return plan_ ? plan_->lef_macros : std::vector<std::string>{};
}

std::size_t DigitalImportModel::warning_count() const {
  if (!plan_) return 0;
  const auto warning = [](Severity s) { return s == Severity::warning; };
  const auto checks = std::count_if(plan_->checks.begin(), plan_->checks.end(),
                                    [&](const BlockCheck& c) { return warning(c.severity); });
  const auto findings = std::count_if(plan_->findings.begin(), plan_->findings.end(),
                                      [&](const Finding& f) { return warning(f.severity); });
  return static_cast<std::size_t>(checks + findings);
}

bool DigitalImportModel::blocked() const {
  if (!plan_) return true;
  const bool failed = std::any_of(plan_->checks.begin(), plan_->checks.end(),
                                  [](const BlockCheck& c) { return c.severity == Severity::error; });
  return failed || (!plan_->lef_macros.empty() && request_.lef_macro.empty());
}

bool DigitalImportModel::can_import() const { return !ipad_ && phase_ == ImportPhase::planned && !blocked(); }

std::string DigitalImportModel::import_label() const {
  const std::size_t n = warning_count();
  if (n == 0) return "Import";
  return "Import with " + std::to_string(n) + (n == 1 ? " warning" : " warnings");
}

ServiceResult DigitalImportModel::commit() {
  if (ipad_) return {false, {{"DIGITAL-BLOCK-011", Severity::error, "block import is available only in the desktop app"}}};
  if (!can_import()) return {false, {}};
  ServiceResult r = service_.commit_import(*plan_);
  if (r.ok) {
    plan_.reset();
    refusal_.clear();
    phase_ = ImportPhase::editing;
  }
  return r;
}

std::string DigitalImportModel::unavailable_text() const { return ipad_ ? desktop_only_import_text() : std::string{}; }

}  // namespace hefesto::shell::digital
