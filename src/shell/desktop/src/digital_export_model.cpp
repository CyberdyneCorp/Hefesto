// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Export Macro dialog and the LVS evidence lines (digital_export_model.hpp).
// Owner: SHELL.

#include "hefesto/shell/digital_export_model.hpp"

#include <algorithm>
#include <utility>

namespace hefesto::shell::digital {

namespace {

bool is_error(const Finding& f) { return f.severity == Severity::error; }

std::size_t warning_count(const std::vector<Finding>& findings) {
  return static_cast<std::size_t>(
      std::count_if(findings.begin(), findings.end(), [](const Finding& f) { return f.severity == Severity::warning; }));
}

std::string package_dir(const MacroExportRequest& r) {
  if (r.folder.empty()) return r.cell;
  return r.folder.back() == '/' ? r.folder + r.cell : r.folder + "/" + r.cell;
}

}  // namespace

std::string export_command(const MacroExportRequest& r) {
  std::string line = "block export " + tcl_word(r.cell) + " " + tcl_word(r.folder);
  if (r.lef == LefMode::full) line += " -full";
  if (r.lef == LefMode::pin_only) line += " -pinonly";
  if (!r.spice_file.empty()) line += " -spice " + tcl_word(r.spice_file);
  for (const std::string& net : r.supply_nets) line += " -supply " + tcl_word(net);
  return line;
}

std::vector<std::string> lvs_evidence_lines(MacroExportService& service, const std::string& top) {
  std::vector<std::string> out;
  const std::vector<std::string> lines = service.evidence(top);
  if (lines.empty()) return out;
  out.emplace_back("Block sign-off evidence:");
  for (const std::string& l : lines) out.push_back("  " + l);
  return out;
}

void DigitalExportModel::open() {
  request_ = MacroExportRequest{};
  request_.cell = service_.edit_cell();
  write_findings_.clear();
  changed();
}

void DigitalExportModel::set_cell(std::string cell) {
  request_.cell = std::move(cell);
  changed();
}

void DigitalExportModel::set_folder(std::string folder) {
  request_.folder = std::move(folder);
  changed();
}

void DigitalExportModel::set_lef_mode(LefMode mode) {
  request_.lef = mode;
  changed();
}

void DigitalExportModel::set_spice_file(std::string file) {
  request_.spice_file = std::move(file);
  changed();
}

void DigitalExportModel::set_supply_nets(const std::string& text) {
  request_.supply_nets.clear();
  std::string word;
  for (const char c : text + " ") {
    if (c != ' ' && c != ',') {
      word += c;
    } else if (!word.empty()) {
      request_.supply_nets.push_back(std::move(word));
      word.clear();
    }
  }
  changed();
}

std::string DigitalExportModel::unavailable_text() const {
  return ipad_ ? "■ DIGITAL-BLOCK-011 Exporting macro packages is available only in the desktop app on Linux and macOS."
               : std::string{};
}

void DigitalExportModel::check() {
  write_findings_.clear();
  if (!available()) {
    plan_.reset();
    return;
  }
  if (request_.cell.empty()) {
    plan_ = MacroExportPlan{{}, {Finding{"DIGITAL-EXPORT-002", Severity::error, "Choose the cell to export."}}, false};
    return;
  }
  plan_ = service_.plan(request_);
}

std::vector<std::string> DigitalExportModel::finding_lines() const {
  std::vector<std::string> out;
  if (!available()) out.push_back(unavailable_text());
  if (plan_) {
    for (const Finding& f : plan_->findings) out.push_back(finding_line(f));
    if (plan_->folder_exists) {
      out.push_back(finding_line(Finding{"DIGITAL-EXPORT-005", Severity::error,
                                         package_dir(request_) + " exists; choose another folder or remove it."}));
    }
  }
  for (const Finding& f : write_findings_) out.push_back(finding_line(f));
  return out;
}

std::vector<std::string> DigitalExportModel::package_lines() const {
  std::vector<std::string> out;
  if (!plan_) return out;
  for (const std::string& p : plan_->paths) out.push_back(package_dir(request_) + "/" + p);
  return out;
}

bool DigitalExportModel::can_export() const {
  return available() && plan_.has_value() && !plan_->folder_exists && !plan_->paths.empty() &&
         std::none_of(plan_->findings.begin(), plan_->findings.end(), is_error);
}

std::string DigitalExportModel::export_label() const {
  const std::size_t n = plan_ ? warning_count(plan_->findings) : 0;
  if (n == 0) return "Export";
  return "Export with " + std::to_string(n) + (n == 1 ? " warning" : " warnings");
}

ServiceResult DigitalExportModel::export_package() {
  if (!can_export()) return ServiceResult{false, {}};
  const ServiceResult r = service_.write(request_);
  write_findings_ = r.findings;
  if (r.ok) plan_.reset();
  return r;
}

}  // namespace hefesto::shell::digital
