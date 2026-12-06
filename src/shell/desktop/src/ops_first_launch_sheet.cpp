// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The first-launch sheet window (ops_first_launch_sheet.hpp). Owner: SHELL.

#include "ops_first_launch_sheet.hpp"

#include <string>
#include <utility>

namespace hefesto::shell::operations {

namespace {

constexpr int kWidth = 600;
constexpr int kHeight = 560;
constexpr float kPad = 16.0F;

}  // namespace

FirstLaunchSheet::FirstLaunchSheet(ScreenContext& ctx, RunLine run, Finished finished, OpenPreview preview)
    : ctx_(ctx), run_(std::move(run)), finished_(std::move(finished)), preview_(std::move(preview)), window_(ctx) {}

void FirstLaunchSheet::show(FirstLaunchModel model) {
  model_ = model;
  if (!model_.is_open()) return;
  if (window_.open("Privacy and updates", kWidth, kHeight, [this] { finish(model_.close()); })) build();
  update();
}

void FirstLaunchSheet::build() {
  const FirstLaunchView view = model_.view();
  ui::Box column = ui::Box::vertical();
  column.set_padding(kPad, kPad, kPad, kPad);
  column.set_spacing(12.0F);
  column.add(body_label(ctx_, view.intro));
  add_crash_row(column, view);
  add_switch_row(column, view.categories[1], view.telemetry, true);
  add_switch_row(column, view.categories[2], view.update_checks, false);
  add_buttons(column);
  column.set_accessible_name(view.title);
  window_.window()->set_content(column);
}

void FirstLaunchSheet::add_crash_row(ui::Box& column, const FirstLaunchView& view) {
  ui::Label title = ui::Label::create(view.categories[0].title);
  title.set_font_size(13.0F);
  column.add(title);
  ui::Box row = button_row();
  for (std::size_t i = 0; i < kCrashChoiceLabels.size(); ++i) {
    crash_buttons_.at(i) = ui::Button::create(kCrashChoiceLabels.at(i), false);
    crash_buttons_.at(i)->set_accessible_name("Crash reports " + std::string{kCrashChoiceLabels.at(i)});
    crash_buttons_.at(i)->on_click([this, i] {
      model_.set_crash(static_cast<CrashChoice>(i));
      update();
    });
    row.add(*crash_buttons_.at(i));
  }
  column.add(row);
  column.add(body_label(ctx_, view.categories[0].sends));
}

void FirstLaunchSheet::add_switch_row(ui::Box& column, const ConsentCategory& category, bool checked, bool telemetry) {
  auto box = ui::CheckBox::create(category.title);
  box->set_checked(checked);
  box->on_toggle([this, telemetry](bool on) {
    if (telemetry) {
      model_.set_telemetry(on);
    } else {
      model_.set_update_checks(on);
    }
  });
  column.add(*box);
  column.add(body_label(ctx_, category.sends));
  switches_.push_back(std::move(box));
}

void FirstLaunchSheet::add_buttons(ui::Box& column) {
  ui::Box row = button_row();
  auto preview = ui::Button::create("Preview what is sent…", false);
  preview->on_click([this] {
    if (preview_) preview_();
  });
  auto accept = ui::Button::create(model_.view().accept_label, true);
  accept->on_click([this] { finish(model_.accept()); });
  row.add(*preview);
  row.add(caption_label(ctx_, model_.view().defaults_line), 1.0F);
  row.add(*accept);
  column.add(row);
  buttons_.push_back(std::move(preview));
  buttons_.push_back(std::move(accept));
}

void FirstLaunchSheet::update() {
  const int chosen = model_.view().crash;
  for (std::size_t i = 0; i < crash_buttons_.size(); ++i) {
    if (crash_buttons_.at(i)) crash_buttons_.at(i)->set_primary(static_cast<int>(i) == chosen);
  }
}

void FirstLaunchSheet::finish(const std::vector<std::string>& lines) {
  if (lines.empty()) return;  // already answered
  for (const std::string& line : lines) {
    if (run_) (void)run_(line);
  }
  window_.request_close();
  if (finished_) finished_(model_.choices());
}

}  // namespace hefesto::shell::operations
