// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Settings > Privacy & Updates, round-1 part (board
// docs/design/mockups/Operations.dc.html pins 2-4; openspec/changes/m13-operations
// task 15.2, design D5, D16; capability hefesto-product-operations,
// requirements "Operations settings and consent" and "Crash report storage
// and preview"; Q-TAPEOUT-126, -130, -131, -134).
//
// PrivacyPaneModel: the crash-report mode and the usage-statistics switch
// with where each value comes from; a value the site (administrator) layer
// forces is shown disabled with the lock line, and changing it issues
// nothing. CrashReportListModel: the local reports (`crashreport list`),
// Show (`crashreport show <id>`, opened in the preview sheet), Delete and
// Delete All. PreviewSheetModel: the exact bytes of each category as the
// core preview command printed them, untouched, with their byte count.
//
// Every action returns the console line it issues. Core-free and
// toolkit-free; unit-tested headless (tests/unit/shell/ops_settings_model_test.cpp).
//
// Owner: SHELL (openspec/changes/m13-operations/design.md D3).

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ops_first_launch_model.hpp"

namespace hefesto::shell::operations {

/// Where an effective consent value comes from (design D5 `Source`).
enum class SettingSource : std::uint8_t { builtin, user, administrator };

/// The consent settings as resolved by the core (ops::consent::resolve).
struct PrivacyState {
  ConsentChoices choices;
  SettingSource crash_source = SettingSource::builtin;
  SettingSource telemetry_source = SettingSource::builtin;
  SettingSource update_checks_source = SettingSource::builtin;
};

/// The lock lines of the board (pin 3).
inline constexpr std::string_view kCrashLockText = "Set by your administrator";
inline constexpr std::string_view kTelemetryLockText = "Turned off by your administrator";

/// At most this many pending reports are kept (Q-TAPEOUT-130).
inline constexpr std::size_t kMaxPendingReports = 20;

/// One local crash report row.
struct CrashReportRow {
  std::string id;       // full report id
  std::string time;     // as listed
  std::string process;  // hefesto, hefesto-cli, hefesto-simd

  friend bool operator==(const CrashReportRow&, const CrashReportRow&) = default;
};

/// Rows from the text `crashreport list` printed: one report per line,
/// "<id> <time...> <process>" (the id first, the process last, the time in
/// between); blank lines and lines with fewer than three words are skipped.
[[nodiscard]] std::vector<CrashReportRow> parse_crash_report_list(std::string_view text);

struct PrivacyPaneView {
  int crash = 0;                 // index into kCrashChoiceLabels
  bool crash_locked = false;
  std::string crash_lock_text;   // empty unless locked
  bool telemetry = false;
  bool telemetry_locked = false;
  std::string telemetry_lock_text;
  std::string telemetry_label;   // "On" / "Off"

  friend bool operator==(const PrivacyPaneView&, const PrivacyPaneView&) = default;
};

class PrivacyPaneModel {
 public:
  explicit PrivacyPaneModel(PrivacyState state) : state_(state) {}

  [[nodiscard]] PrivacyPaneView view() const;
  [[nodiscard]] const PrivacyState& state() const noexcept { return state_; }
  /// The core resolved new values (after a command, or a site-layer change).
  void set_state(PrivacyState state) noexcept { state_ = state; }

  /// The line that sets the crash-report mode; nullopt when the
  /// administrator forces it or it is unchanged.
  [[nodiscard]] std::optional<std::string> choose_crash(CrashChoice choice);
  /// The line that switches usage statistics; nullopt when forced off or unchanged.
  [[nodiscard]] std::optional<std::string> set_telemetry(bool on);

 private:
  PrivacyState state_;
};

struct CrashReportListView {
  struct Row {
    std::string short_id;  // the first 8 characters
    std::string time;
    std::string process;
  };
  std::vector<Row> rows;
  std::string count_text;  // "2 of at most 20 kept", "No crash reports"
  bool delete_all_enabled = false;
};

class CrashReportListModel {
 public:
  /// The line that lists the reports (its output feeds set_rows).
  static constexpr std::string_view kListLine = "crashreport list";

  void set_rows(std::vector<CrashReportRow> rows) { rows_ = std::move(rows); }
  [[nodiscard]] const std::vector<CrashReportRow>& rows() const noexcept { return rows_; }
  [[nodiscard]] CrashReportListView view() const;

  /// The line that shows row `index`'s report; nullopt for a bad index.
  [[nodiscard]] std::optional<std::string> show(std::size_t index) const;
  /// The line that deletes row `index`'s report; nullopt for a bad index.
  [[nodiscard]] std::optional<std::string> remove(std::size_t index) const;
  /// "crashreport delete all"; nullopt when there is nothing to delete.
  [[nodiscard]] std::optional<std::string> remove_all() const;

 private:
  std::vector<CrashReportRow> rows_;
};

/// The preview sheet's categories, in tab order.
enum class PreviewCategory : std::uint8_t { crash_report, telemetry, update_check };

inline constexpr std::array<std::string_view, 3> kPreviewTabLabels = {"Crash report", "Usage statistics", "Update check"};

/// The core preview command of a category: "preferences preview crash-report".
[[nodiscard]] std::string preview_line(PreviewCategory category);
/// The line for a pending report's own bytes (Show): "crashreport show <id>".
[[nodiscard]] std::string show_report_line(std::string_view id);

struct PreviewSheetView {
  std::string title = "What Hefesto sends";
  int tab = 0;
  std::string bytes;       // exactly as received
  std::string size_text;   // "exact bytes · 812 B"
  bool loading = false;    // no bytes received yet for this tab
};

class PreviewSheetModel {
 public:
  /// Opens on `category`; returns the line that fetches its bytes.
  [[nodiscard]] std::string open(PreviewCategory category);
  /// Opens on a pending report (Show in the report list).
  [[nodiscard]] std::string open_report(std::string_view id);
  /// The bytes of the line last returned, exactly as the command printed them.
  void set_bytes(std::string bytes);

  [[nodiscard]] PreviewSheetView view() const;
  /// What Copy puts on the clipboard: the same bytes.
  [[nodiscard]] const std::string& copy_text() const noexcept { return bytes_; }

 private:
  PreviewCategory category_ = PreviewCategory::crash_report;
  std::string bytes_;
  bool received_ = false;
};

/// "812 B", "1.5 KiB" (one decimal from 1 KiB on).
[[nodiscard]] std::string byte_count_text(std::size_t bytes);

}  // namespace hefesto::shell::operations
