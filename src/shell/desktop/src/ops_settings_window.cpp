// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Settings > Privacy & Updates and the preview sheet windows
// (ops_settings_window.hpp). Owner: SHELL.

#include "ops_settings_window.hpp"

#include <utility>

namespace hefesto::shell::operations {

namespace {

constexpr float kPad = 16.0F;
constexpr int kPreviewWidth = 660;
constexpr int kPreviewHeight = 560;
constexpr int kSettingsWidth = 620;
constexpr int kSettingsHeight = 560;

ui::Box padded_column() {
  ui::Box column = ui::Box::vertical();
  column.set_padding(kPad, kPad, kPad, kPad);
  column.set_spacing(10.0F);
  return column;
}

}  // namespace

// --- PreviewWindow -------------------------------------------------------------------

PreviewWindow::PreviewWindow(ScreenContext& ctx, RunLine run) : ctx_(ctx), run_(std::move(run)), window_(ctx) {}

void PreviewWindow::open(PreviewCategory category) {
  ensure_built();
  fetch(model_.open(category));
}

void PreviewWindow::open_report(const std::string& id) {
  ensure_built();
  fetch(model_.open_report(id));
}

void PreviewWindow::ensure_built() {
  if (!window_.open("What Hefesto sends", kPreviewWidth, kPreviewHeight, [this] { window_.request_close(); })) return;
  ui::Box column = padded_column();
  ui::Box tabs = button_row();
  for (std::size_t i = 0; i < kPreviewTabLabels.size(); ++i) {
    tabs_.at(i) = ui::Button::create(kPreviewTabLabels.at(i), false);
    tabs_.at(i)->on_click([this, i] { fetch(model_.open(static_cast<PreviewCategory>(i))); });
    tabs.add(*tabs_.at(i));
  }
  column.add(tabs);
  bytes_.emplace(ui::Label::create({}));
  bytes_->set_font(ctx_.runtime.mono_font());
  bytes_->set_font_size(11.5F);
  bytes_->set_selectable(true);
  bytes_->set_accessible_name("The exact bytes that would be sent");
  ui::ScrollBox scroll = ui::ScrollBox::create();
  scroll.add(*bytes_);
  column.add(scroll, 1.0F);
  ui::Box row = button_row();
  copy_ = ui::Button::create("Copy", false);
  copy_->on_click([this] { ui::set_clipboard_text(model_.copy_text()); });
  done_ = ui::Button::create("Done", true);
  done_->on_click([this] { window_.request_close(); });
  size_.emplace(caption_label(ctx_, {}));
  row.add(*copy_);
  row.add(*size_, 1.0F);
  row.add(*done_);
  column.add(row);
  window_.window()->set_content(column);
}

void PreviewWindow::fetch(const std::string& line) {
  const cmd::CommandResult result = run_ ? run_(line) : cmd::CommandResult::success();
  model_.set_bytes(result.ok() ? command_output(result) : command_errors(result));
  update();
}

void PreviewWindow::update() {
  const PreviewSheetView view = model_.view();
  for (std::size_t i = 0; i < tabs_.size(); ++i) {
    if (tabs_.at(i)) tabs_.at(i)->set_primary(static_cast<int>(i) == view.tab);
  }
  if (bytes_) bytes_->set_text(view.bytes);
  if (size_) size_->set_text(view.size_text);
}

// --- PrivacySettingsWindow -----------------------------------------------------------

PrivacySettingsWindow::PrivacySettingsWindow(ScreenContext& ctx, RunLine run, ReadPrivacyState read,
                                             PreviewWindow& preview)
    : ctx_(ctx), run_(std::move(run)), read_(std::move(read)), preview_(preview), window_(ctx) {}

void PrivacySettingsWindow::open() {
  pane_.set_state(read_ ? read_() : PrivacyState{});
  if (window_.open("Settings: Privacy & Updates", kSettingsWidth, kSettingsHeight,
                   [this] { window_.request_close(); })) {
    build();
  }
  refresh_reports();
  update();
}

void PrivacySettingsWindow::build() {
  ui::Box column = padded_column();
  add_crash_rows(column);
  add_report_rows(column);
  add_telemetry_rows(column);
  auto preview = ui::Button::create("Preview What Is Sent…", false);
  preview->on_click([this] { preview_.open(PreviewCategory::crash_report); });
  column.add(*preview);
  status_.emplace(caption_label(ctx_, {}));
  column.add(*status_);
  buttons_.push_back(std::move(preview));
  window_.window()->set_content(column);
}

void PrivacySettingsWindow::add_crash_rows(ui::Box& column) {
  column.add(caption_label(ctx_, "CRASH REPORTS"));
  ui::Box row = button_row();
  for (std::size_t i = 0; i < kCrashChoiceLabels.size(); ++i) {
    crash_buttons_.at(i) = ui::Button::create(kCrashChoiceLabels.at(i), false);
    crash_buttons_.at(i)->on_click([this, i] { run_line(pane_.choose_crash(static_cast<CrashChoice>(i))); });
    row.add(*crash_buttons_.at(i));
  }
  crash_lock_.emplace(caption_label(ctx_, {}));
  crash_lock_->set_color(ctx_.tokens().warning_text);
  row.add_centered(*crash_lock_);
  column.add(row);
}

void PrivacySettingsWindow::add_report_rows(ui::Box& column) {
  table_ = ui::Table::create();
  table_->add_column("Report", 90.0F, 0.0F, false);
  table_->add_column("Time", 140.0F, 1.0F, false);
  table_->add_column("Process", 120.0F, 0.0F, false);
  table_->on_select([this](int row) { selected_ = row; });
  table_->on_activate([this](int row) {
    if (row >= 0 && static_cast<std::size_t>(row) < reports_.rows().size()) {
      preview_.open_report(reports_.rows()[static_cast<std::size_t>(row)].id);
    }
  });
  table_->set_min_size(-1.0F, 120.0F);
  column.add(*table_, 1.0F);
  ui::Box row = button_row();
  auto show = ui::Button::create("Show", false);
  show->on_click([this] {
    if (selected_ >= 0 && static_cast<std::size_t>(selected_) < reports_.rows().size()) {
      preview_.open_report(reports_.rows()[static_cast<std::size_t>(selected_)].id);
    }
  });
  auto remove = ui::Button::create("Delete", false);
  remove->on_click([this] { run_line(reports_.remove(static_cast<std::size_t>(selected_))); });
  auto remove_all = ui::Button::create("Delete All Crash Reports", false);
  remove_all->on_click([this] { run_line(reports_.remove_all()); });
  count_.emplace(caption_label(ctx_, {}));
  row.add(*show);
  row.add(*remove);
  row.add(*remove_all);
  row.add(*count_, 1.0F);
  column.add(row);
  buttons_.push_back(std::move(show));
  buttons_.push_back(std::move(remove));
  buttons_.push_back(std::move(remove_all));
}

void PrivacySettingsWindow::add_telemetry_rows(ui::Box& column) {
  column.add(caption_label(ctx_, "USAGE STATISTICS"));
  ui::Box row = button_row();
  telemetry_ = ui::CheckBox::create("Send usage statistics");
  telemetry_->on_toggle([this](bool on) { run_line(pane_.set_telemetry(on)); });
  telemetry_lock_.emplace(caption_label(ctx_, {}));
  telemetry_lock_->set_color(ctx_.tokens().warning_text);
  row.add(*telemetry_);
  row.add_centered(*telemetry_lock_);
  column.add(row);
}

void PrivacySettingsWindow::refresh_reports() {
  const cmd::CommandResult result =
      run_ ? run_(std::string{CrashReportListModel::kListLine}) : cmd::CommandResult::success();
  reports_.set_rows(result.ok() ? parse_crash_report_list(command_output(result)) : std::vector<CrashReportRow>{});
  if (status_) status_->set_text(result.ok() ? std::string{} : command_errors(result));
  selected_ = -1;
}

void PrivacySettingsWindow::run_line(const std::optional<std::string>& line) {
  if (!line || !run_) {
    update();  // a locked control snaps back to the forced value
    return;
  }
  const cmd::CommandResult result = run_(*line);
  if (status_) status_->set_text(result.ok() ? std::string{} : command_errors(result));
  if (line->starts_with("crashreport")) refresh_reports();
  if (read_) pane_.set_state(read_());
  update();
}

void PrivacySettingsWindow::update() {
  const PrivacyPaneView view = pane_.view();
  for (std::size_t i = 0; i < crash_buttons_.size(); ++i) {
    if (!crash_buttons_.at(i)) continue;
    crash_buttons_.at(i)->set_primary(static_cast<int>(i) == view.crash);
    crash_buttons_.at(i)->set_enabled(!view.crash_locked);
  }
  if (crash_lock_) crash_lock_->set_text(view.crash_lock_text);
  if (telemetry_) {
    telemetry_->set_checked(view.telemetry);
    telemetry_->set_enabled(!view.telemetry_locked);
  }
  if (telemetry_lock_) telemetry_lock_->set_text(view.telemetry_lock_text);
  const CrashReportListView list = reports_.view();
  if (table_) {
    table_->set_rows(static_cast<int>(list.rows.size()), [list](int row, int column) {
      const CrashReportListView::Row& r = list.rows.at(static_cast<std::size_t>(row));
      return column == 0 ? r.short_id : (column == 1 ? r.time : r.process);
    });
  }
  if (count_) count_->set_text(list.count_text);
}

}  // namespace hefesto::shell::operations
