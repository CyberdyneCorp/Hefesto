// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Settings > Privacy & Updates, round-1 part, and the preview sheet (board
// docs/design/mockups/Operations.dc.html pins 2-4; models
// ops_settings_model.hpp; openspec/changes/m13-operations task 15.2).
// PrivacySettingsWindow: the crash-report mode, the usage-statistics
// switch (both shown disabled with the lock line when the administrator
// forces them), the crash report list from `crashreport list` with Show,
// Delete and Delete All, and Preview. PreviewWindow: the exact bytes of a
// category or of one pending report, selectable, with Copy. Every action
// runs its console line through `run`.
//
// Owner: SHELL (openspec/changes/m13-operations/design.md D3).

#pragma once

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "ops_settings_model.hpp"
#include "ops_window_support.hpp"

namespace hefesto::shell::operations {

class PreviewWindow {
 public:
  PreviewWindow(ScreenContext& ctx, RunLine run);

  /// Opens (or raises) the sheet on `category`.
  void open(PreviewCategory category);
  /// Opens it on a pending report's own bytes (Show).
  void open_report(const std::string& id);
  void sync() { window_.sync(); }
  [[nodiscard]] bool is_open() const noexcept { return window_.is_open(); }

 private:
  void ensure_built();
  void fetch(const std::string& line);
  void update();

  ScreenContext& ctx_;
  RunLine run_;
  OpsWindow window_;
  PreviewSheetModel model_;
  std::array<std::unique_ptr<ui::Button>, 3> tabs_;
  std::unique_ptr<ui::Button> copy_;
  std::unique_ptr<ui::Button> done_;
  std::optional<ui::Label> bytes_;
  std::optional<ui::Label> size_;
};

/// The consent state the pane starts from (the core's resolved settings).
using ReadPrivacyState = std::function<PrivacyState()>;

class PrivacySettingsWindow {
 public:
  PrivacySettingsWindow(ScreenContext& ctx, RunLine run, ReadPrivacyState read, PreviewWindow& preview);

  void open();
  void sync() { window_.sync(); }
  [[nodiscard]] bool is_open() const noexcept { return window_.is_open(); }

 private:
  void build();
  void add_crash_rows(ui::Box& column);
  void add_report_rows(ui::Box& column);
  void add_telemetry_rows(ui::Box& column);
  void refresh_reports();
  void run_line(const std::optional<std::string>& line);
  void update();

  ScreenContext& ctx_;
  RunLine run_;
  ReadPrivacyState read_;
  PreviewWindow& preview_;
  OpsWindow window_;
  PrivacyPaneModel pane_{PrivacyState{}};
  CrashReportListModel reports_;
  int selected_ = -1;
  std::array<std::unique_ptr<ui::Button>, 3> crash_buttons_;
  std::unique_ptr<ui::CheckBox> telemetry_;
  std::unique_ptr<ui::Table> table_;
  std::vector<std::unique_ptr<ui::Button>> buttons_;
  std::optional<ui::Label> crash_lock_;
  std::optional<ui::Label> telemetry_lock_;
  std::optional<ui::Label> count_;
  std::optional<ui::Label> status_;
};

}  // namespace hefesto::shell::operations
