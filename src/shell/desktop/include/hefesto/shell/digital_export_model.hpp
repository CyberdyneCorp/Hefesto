// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Export Macro dialog and the LVS sign-off evidence line (board
// docs/design/mockups/DigitalResults.dc.html pin 6; openspec/changes/
// m10-digital-flow task 13.4, design D12, D14; capability
// digital-flow-mixed-signal, requirements "Export for top-level digital
// flows", "Pre-export pin checks", "Platform availability" and "Hierarchical
// LVS with blocks"):
//
//   - MacroExportService: the edit cell, the plan of the export
//     (macro::plan_macro_export: pre-export errors DIGITAL-EXPORT-002 and
//     warnings DIGITAL-EXPORT-004, the package paths; writes nothing), whether
//     the package folder exists (DIGITAL-EXPORT-005), the write (the
//     `block export …` line through the window's script action, echoed and
//     logged), and the blocks' sign-off evidence (netlist::signoff_evidence).
//   - DigitalExportModel: cell, parent folder, LEF mode (`-hide` by default,
//     full, `-pinonly`), the SPICE option (an extracted SPICE file), supply
//     nets; Check plans; Export is enabled only when the plan has no error
//     and the folder does not exist yet (the refusal is shown before the
//     write: DIGITAL-EXPORT-005); desktop only (DIGITAL-BLOCK-011's text on
//     iPadOS, the dialog disabled in place).
//   - lvs_evidence_lines: the LVS panel's evidence lines ("Block sign-off
//     evidence: spm: design__lvs_error__count 0, …"); the LVS panel is M9's
//     (lvs_panel.cpp) and shows them through this function.
//
// Toolkit-free and unit-tested. Owner: SHELL.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/shell/digital_block_service.hpp"

namespace hefesto::shell::digital {

enum class LefMode : std::uint8_t { hide, full, pin_only };

struct MacroExportRequest {
  std::string cell;
  std::string folder;  // the parent folder; the package is <folder>/<cell>
  LefMode lef = LefMode::hide;
  std::string spice_file;  // "" = no SPICE view
  std::vector<std::string> supply_nets;

  friend bool operator==(const MacroExportRequest&, const MacroExportRequest&) = default;
};

struct MacroExportPlan {
  std::vector<std::string> paths;  // package-relative, write order
  std::vector<Finding> findings;   // errors stop the export; warnings are listed
  bool folder_exists = false;      // <folder>/<cell> exists (DIGITAL-EXPORT-005)
};

class MacroExportService {
 public:
  virtual ~MacroExportService() = default;
  /// The cell the dialog exports by default (the edit cell); "" when none.
  [[nodiscard]] virtual std::string edit_cell() = 0;
  [[nodiscard]] virtual MacroExportPlan plan(const MacroExportRequest& request) = 0;
  /// Writes the package (`block export …`): one call, nothing left on error.
  virtual ServiceResult write(const MacroExportRequest& request) = 0;
  /// The sign-off evidence lines of the blocks under `top` ("" = the edit cell).
  [[nodiscard]] virtual std::vector<std::string> evidence(const std::string& top) = 0;
};

/// `block export <cell> <folder> [-full|-pinonly] [-spice <file>] [-supply <net>]...`
[[nodiscard]] std::string export_command(const MacroExportRequest& request);

/// The LVS panel's lines: "Block sign-off evidence:" then one line per block
/// under `top`; empty when the cell holds no block.
[[nodiscard]] std::vector<std::string> lvs_evidence_lines(MacroExportService& service, const std::string& top);

class DigitalExportModel {
 public:
  explicit DigitalExportModel(MacroExportService& service, bool ipad = false) : service_(service), ipad_(ipad) {}

  /// Opens the dialog on the edit cell.
  void open();
  [[nodiscard]] const MacroExportRequest& request() const noexcept { return request_; }
  void set_cell(std::string cell);
  void set_folder(std::string folder);
  void set_lef_mode(LefMode mode);
  void set_spice_file(std::string file);
  /// Supply nets as typed, separated by spaces or commas.
  void set_supply_nets(const std::string& text);

  [[nodiscard]] bool available() const noexcept { return !ipad_; }
  [[nodiscard]] std::string unavailable_text() const;
  /// Plans the export (pre-export checks); stale after any change.
  void check();
  [[nodiscard]] bool checked() const noexcept { return plan_.has_value(); }
  [[nodiscard]] std::vector<std::string> finding_lines() const;
  [[nodiscard]] std::vector<std::string> package_lines() const;
  [[nodiscard]] std::string command() const { return export_command(request_); }
  [[nodiscard]] bool can_export() const;
  /// "Export" or "Export with 2 warnings".
  [[nodiscard]] std::string export_label() const;
  ServiceResult export_package();

 private:
  void changed() { plan_.reset(); }

  MacroExportService& service_;
  bool ipad_ = false;
  MacroExportRequest request_;
  std::optional<MacroExportPlan> plan_;
  std::vector<Finding> write_findings_;
};

}  // namespace hefesto::shell::digital
