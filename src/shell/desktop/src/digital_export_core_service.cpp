// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// CoreMacroExportService (digital_export_core_service.hpp). Owner: SHELL.

#include "hefesto/shell/digital_export_core_service.hpp"

#include <utility>

#include "hefesto/cmd/command.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/digital/export/export.hpp"
#include "hefesto/digital/netlist/netlist.hpp"
#include "hefesto/digital/platform.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::shell::digital {

namespace core = ::hefesto::digital;

namespace {

Severity severity_of(diag::Severity s) {
  switch (s) {
    case diag::Severity::error:
      return Severity::error;
    case diag::Severity::warning:
      return Severity::warning;
    default:
      return Severity::info;
  }
}

Finding finding_of(const diag::Diagnostic& d) { return Finding{d.code, severity_of(d.severity), d.text}; }

db::CellDef* work_cell(editor::EditorState& editor) {
  return editor.edit_cell != nullptr ? editor.edit_cell : editor.edit_root;
}

core::macro::ExportOptions options_of(const MacroExportRequest& r) {
  core::macro::ExportOptions o;
  o.full_lef = r.lef == LefMode::full;
  o.pin_only = r.lef == LefMode::pin_only;
  o.supply_nets = r.supply_nets;
  o.platform = core::build_platform();
  return o;
}

}  // namespace

CoreMacroExportService::CoreMacroExportService(editor::EditorState& editor, platform::FileSystem& files, RunLine run)
    : editor_(editor), files_(files), run_(std::move(run)) {}

std::string CoreMacroExportService::edit_cell() {
  const db::CellDef* cell = work_cell(editor_);
  return cell != nullptr ? cell->name() : std::string{};
}

MacroExportPlan CoreMacroExportService::plan(const MacroExportRequest& request) {
  MacroExportPlan out;
  db::CellDef* cell = editor_.cells.find(request.cell);
  if (cell == nullptr) {
    out.findings.push_back(Finding{"DIGITAL-EXPORT-002", Severity::error, "Cell " + request.cell + " is not loaded."});
    return out;
  }
  core::macro::ExportOptions options = options_of(request);
  if (!request.spice_file.empty()) {
    auto text = files_.read(request.spice_file);
    if (!text.ok()) {
      out.findings.push_back(finding_of(text.error()));
      return out;
    }
    options.spice = std::move(text).value();
  }
  auto package = core::macro::plan_macro_export(editor_, *cell, options);
  if (!package.ok()) {
    out.findings.push_back(finding_of(package.error()));
    return out;
  }
  out.paths = package.value().paths();
  for (const diag::Diagnostic& w : package.value().warnings) out.findings.push_back(finding_of(w));
  out.folder_exists = files_.exists(platform::Path{request.folder} / request.cell);
  return out;
}

ServiceResult CoreMacroExportService::write(const MacroExportRequest& request) {
  if (!run_) {
    return ServiceResult{false, {Finding{std::string{diag::codes::kCmdSession}, Severity::error,
                                         "No command runner: '" + export_command(request) + "' was not run."}}};
  }
  const cmd::CommandResult r = run_(export_command(request));
  ServiceResult out;
  out.ok = r.ok();
  for (const diag::Diagnostic& d : r.diagnostics) {
    if (d.severity != diag::Severity::info) out.findings.push_back(finding_of(d));
  }
  return out;
}

std::vector<std::string> CoreMacroExportService::evidence(const std::string& top) {
  std::vector<std::string> out;
  const db::CellDef* cell = top.empty() ? work_cell(editor_) : editor_.cells.find(top);
  if (cell == nullptr) return out;
  for (const core::netlist::Evidence& e : core::netlist::signoff_evidence(editor_, *cell)) out.push_back(e.line());
  return out;
}

}  // namespace hefesto::shell::digital
