// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Flow Designs list and the configuration editor's view models (board
// docs/design/mockups/DigitalFlowRun.dc.html pins 1-3; openspec/changes/
// m10-digital-flow task 10.2, design D8, D14; capability digital-flow-run,
// requirements "Design directory and configuration file" and
// "Configuration editor"):
//
//   - DigitalFlowDesignsModel: one row per flow design with its
//     configuration file (several: the user picks one), its last run's
//     status and an active-run mark; "New flow design…" checks its fields
//     and asks the CONFIG service to write the minimal configuration;
//   - DigitalFlowConfigModel: the key table (key, value as source text,
//     type, default, documentation from the bundled catalogue of a tested
//     version, Q-DIGITAL-20), a filter, the detail of the selected key,
//     edits staged and validated against the type before saving (Wrong
//     type: Save refused, the expected type named; unknown keys are
//     warnings and only for a tested version), and the read-only banner for
//     a Tcl configuration or a YAML construct outside the subset
//     (DIGITAL-CONFIG-028; still launchable). Preprocessor expressions are
//     never evaluated: `dir::`, `pdk_dir::`, `ref::`, `refg::` and `expr::`
//     values pass any type check.
//
// Toolkit-free and unit-tested. Owner: SHELL.

#pragma once

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/shell/digital_flow_service.hpp"

namespace hefesto::shell::digital {

// --- Flow Designs list -------------------------------------------------------------------------

struct FlowDesignRow {
  std::string name;
  std::string config;  // "config.yaml", "config.tcl · read-only", "2 configurations"
  std::string status;  // "● succeeded · RUN_…", "never run", "◆ running"
  bool selected = false;
};

class DigitalFlowDesignsModel {
 public:
  explicit DigitalFlowDesignsModel(FlowConfigService& service) : service_(service) {}

  void refresh();
  [[nodiscard]] std::vector<FlowDesignRow> rows() const;
  void select(const std::string& name);
  [[nodiscard]] const FlowDesign* selected() const;
  /// The configuration files to pick from (more than one in the folder).
  [[nodiscard]] std::vector<std::string> config_choices() const;
  /// Picks one of config_choices(); false for another name.
  bool choose_config(const std::string& file);
  /// The configuration Open edits: the only one, or the one picked.
  [[nodiscard]] std::optional<std::string> config_to_open() const;

  /// The new-design fields' error ("" when valid).
  [[nodiscard]] static std::string new_design_error(const NewDesignRequest& request);
  /// Creates the design (refused with the field error); refreshes and selects it.
  ServiceResult create(const NewDesignRequest& request);

 private:
  FlowConfigService& service_;
  std::vector<FlowDesign> designs_;
  std::optional<std::string> selected_;
  std::optional<std::string> chosen_config_;
};

// --- configuration editor ----------------------------------------------------------------------

/// The value check of the editor: nullopt when `text` fits `entry`'s type
/// (any value when the type is unknown or the value is a preprocessor
/// expression); else DIGITAL-CONFIG-003 naming the expected type.
[[nodiscard]] std::optional<Finding> check_value(const std::string& key, const CatalogueEntry* entry,
                                                 const std::string& text);

/// True for a LibreLane preprocessor expression (`dir::`, `pdk_dir::`, `ref::`, `refg::`, `expr::`).
[[nodiscard]] bool is_preprocessor_expression(const std::string& text);

struct ConfigRow {
  std::string key;
  std::string value;          // staged value, else the document's; "" for a catalogue-only key
  std::string type;           // "" without a catalogue
  std::string default_value;
  std::string documentation;  // first line
  std::string mark;           // "■ expects a number", "▲ unknown key", "" fine
  bool in_document = true;
  bool edited = false;
  bool selected = false;
};

struct ConfigKeyDetail {
  std::string key;
  std::string type;
  std::string default_value;
  std::string documentation;
  std::vector<std::string> choices;
};

class DigitalFlowConfigModel {
 public:
  explicit DigitalFlowConfigModel(FlowConfigService& service) : service_(service) {}

  /// Opens a configuration; false (with findings()) when it cannot be read.
  bool open(const std::string& design_dir, const std::string& config_file);
  [[nodiscard]] bool is_open() const noexcept { return doc_.has_value(); }
  [[nodiscard]] std::string title() const;  // "spm · config.yaml"
  /// The read-only banner ("" when editable).
  [[nodiscard]] std::string banner() const;
  [[nodiscard]] bool read_only() const;
  /// "Types from LibreLane 3.0.17" or the untested-version note.
  [[nodiscard]] std::string catalogue_note() const;

  void set_filter(std::string text);
  /// Also lists the catalogue's keys the document does not set.
  void set_show_catalogue(bool show);
  [[nodiscard]] std::vector<ConfigRow> rows() const;
  void select(const std::string& key);
  [[nodiscard]] std::optional<ConfigKeyDetail> detail() const;

  /// Stages `key` = `text`; the check's finding when the value does not fit
  /// (the edit is kept, Save stays off). Read-only: refused, nothing staged.
  std::optional<Finding> edit(const std::string& key, const std::string& text);
  void revert();
  [[nodiscard]] bool dirty() const noexcept { return !staged_.empty(); }
  /// Every staged value fits its type and the document is editable.
  [[nodiscard]] bool can_save() const;
  /// Sends the staged values in edit order, then saves (one write).
  ServiceResult save();
  [[nodiscard]] const std::vector<Finding>& findings() const noexcept { return findings_; }

 private:
  [[nodiscard]] const CatalogueEntry* entry(const std::string& key) const;
  [[nodiscard]] std::optional<std::string> value_of(const std::string& key) const;
  [[nodiscard]] ConfigRow row_for(const std::string& key, bool in_document) const;
  [[nodiscard]] bool matches(const std::string& key) const;
  [[nodiscard]] ServiceResult refusal() const;
  void append_new(std::vector<ConfigRow>& rows, const std::string& key) const;
  void commit_staged();

  FlowConfigService& service_;
  std::string design_dir_;
  std::optional<ConfigSnapshot> doc_;
  std::map<std::string, CatalogueEntry> catalogue_;
  std::vector<std::pair<std::string, std::string>> staged_;  // edit order
  std::map<std::string, Finding> problems_;                  // staged values that do not fit
  std::string filter_;
  bool show_catalogue_ = false;
  std::optional<std::string> selected_;
  std::vector<Finding> findings_;
};

}  // namespace hefesto::shell::digital
