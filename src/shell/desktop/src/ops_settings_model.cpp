// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Settings > Privacy & Updates view models (ops_settings_model.hpp).
// Owner: SHELL.

#include "ops_settings_model.hpp"

#include <cstdio>
#include <sstream>
#include <utility>

namespace hefesto::shell::operations {

namespace {

constexpr std::size_t kShortIdLength = 8;
constexpr std::size_t kMinListWords = 3;

std::vector<std::string> words_of(const std::string& line) {
  std::istringstream in(line);
  std::vector<std::string> words;
  for (std::string word; in >> word;) words.push_back(std::move(word));
  return words;
}

std::string_view preview_name(PreviewCategory category) noexcept {
  switch (category) {
    case PreviewCategory::telemetry:
      return "telemetry";
    case PreviewCategory::update_check:
      return "update-check";
    case PreviewCategory::crash_report:
      break;
  }
  return "crash-report";
}

}  // namespace

std::vector<CrashReportRow> parse_crash_report_list(std::string_view text) {
  std::vector<CrashReportRow> rows;
  std::istringstream in{std::string{text}};
  for (std::string line; std::getline(in, line);) {
    std::vector<std::string> words = words_of(line);
    if (words.size() < kMinListWords) continue;
    CrashReportRow row;
    row.id = words.front();
    row.process = words.back();
    for (std::size_t i = 1; i + 1 < words.size(); ++i) {
      if (!row.time.empty()) row.time += ' ';
      row.time += words[i];
    }
    rows.push_back(std::move(row));
  }
  return rows;
}

PrivacyPaneView PrivacyPaneModel::view() const {
  PrivacyPaneView view;
  view.crash = static_cast<int>(state_.choices.crash);
  view.crash_locked = state_.crash_source == SettingSource::administrator;
  if (view.crash_locked) view.crash_lock_text = std::string{kCrashLockText};
  view.telemetry = state_.choices.telemetry;
  view.telemetry_locked = state_.telemetry_source == SettingSource::administrator;
  if (view.telemetry_locked) view.telemetry_lock_text = std::string{kTelemetryLockText};
  view.telemetry_label = view.telemetry ? "On" : "Off";
  return view;
}

std::optional<std::string> PrivacyPaneModel::choose_crash(CrashChoice choice) {
  if (state_.crash_source == SettingSource::administrator || choice == state_.choices.crash) return std::nullopt;
  state_.choices.crash = choice;
  state_.crash_source = SettingSource::user;
  return set_crash_line(choice);
}

std::optional<std::string> PrivacyPaneModel::set_telemetry(bool on) {
  if (state_.telemetry_source == SettingSource::administrator || on == state_.choices.telemetry) return std::nullopt;
  state_.choices.telemetry = on;
  state_.telemetry_source = SettingSource::user;
  return set_telemetry_line(on);
}

CrashReportListView CrashReportListModel::view() const {
  CrashReportListView view;
  for (const CrashReportRow& row : rows_) {
    view.rows.push_back({row.id.substr(0, kShortIdLength), row.time, row.process});
  }
  view.count_text = rows_.empty() ? std::string{"No crash reports"}
                                  : std::to_string(rows_.size()) + " of at most " +
                                        std::to_string(kMaxPendingReports) + " kept";
  view.delete_all_enabled = !rows_.empty();
  return view;
}

std::optional<std::string> CrashReportListModel::show(std::size_t index) const {
  if (index >= rows_.size()) return std::nullopt;
  return show_report_line(rows_[index].id);
}

std::optional<std::string> CrashReportListModel::remove(std::size_t index) const {
  if (index >= rows_.size()) return std::nullopt;
  return "crashreport delete " + rows_[index].id;
}

std::optional<std::string> CrashReportListModel::remove_all() const {
  if (rows_.empty()) return std::nullopt;
  return std::string{"crashreport delete all"};
}

std::string preview_line(PreviewCategory category) {
  return "preferences preview " + std::string{preview_name(category)};
}

std::string show_report_line(std::string_view id) { return "crashreport show " + std::string{id}; }

std::string PreviewSheetModel::open(PreviewCategory category) {
  category_ = category;
  bytes_.clear();
  received_ = false;
  return preview_line(category);
}

std::string PreviewSheetModel::open_report(std::string_view id) {
  category_ = PreviewCategory::crash_report;
  bytes_.clear();
  received_ = false;
  return show_report_line(id);
}

void PreviewSheetModel::set_bytes(std::string bytes) {
  bytes_ = std::move(bytes);
  received_ = true;
}

PreviewSheetView PreviewSheetModel::view() const {
  PreviewSheetView view;
  view.tab = static_cast<int>(category_);
  view.bytes = bytes_;
  view.loading = !received_;
  if (received_) view.size_text = "exact bytes · " + byte_count_text(bytes_.size());
  return view;
}

std::string byte_count_text(std::size_t bytes) {
  constexpr std::size_t kKiB = 1024;
  if (bytes < kKiB) return std::to_string(bytes) + " B";
  std::array<char, 32> text{};
  std::snprintf(text.data(), text.size(), "%.1f KiB", static_cast<double>(bytes) / static_cast<double>(kKiB));
  return std::string{text.data()};
}

}  // namespace hefesto::shell::operations
