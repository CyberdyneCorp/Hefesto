// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The New Project wizard window (onboarding_wizard_window.hpp). Owner: SHELL.

#include "onboarding_wizard_window.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <system_error>
#include <utility>

#include "hefesto/pdk/manager.hpp"

namespace hefesto::shell::onboarding {

namespace {

constexpr int kWidth = 660;
constexpr int kHeight = 600;
constexpr float kPad = 16.0F;
constexpr std::array<std::string_view, 3> kBuiltinPdks = {"sky130A", "gf180mcuD", "ihp-sg13g2"};

FolderState probe_folder(const std::string& folder) {
  std::error_code ec;
  const std::filesystem::path path{folder};
  if (!std::filesystem::exists(path, ec)) return FolderState::absent;
  if (!std::filesystem::is_directory(path, ec)) return FolderState::not_a_folder;
  return std::filesystem::is_empty(path, ec) ? FolderState::empty : FolderState::not_empty;
}

std::string home_folder() {
  const char* home = std::getenv("HOME");  // NOLINT(concurrency-mt-unsafe): UI thread at open
  return home != nullptr && *home != '\0' ? std::string{home} : std::string{"/"};
}

std::string step_text(const WizardView& view, std::size_t i) {
  std::string mark = std::to_string(i + 1);
  if (view.step_done.at(i)) mark = "✓";
  if (view.step_error.at(i)) mark = "!";
  return mark + " " + std::string{kWizardStepLabels.at(i)};
}

std::string join_lines(const std::vector<std::string>& lines) {
  std::string text;
  for (const std::string& line : lines) text += (text.empty() ? "" : "\n") + line;
  return text;
}

}  // namespace

std::vector<TemplateOption> builtin_template_options() {
  const std::vector<std::string> pdks(kBuiltinPdks.begin(), kBuiltinPdks.end());
  return {
      TemplateOption{"empty-layout", "Empty layout", "One top cell and the PDK's technology.", pdks, true, {}, {}},
      TemplateOption{"analog-block", "Analog block",
                     "Top schematic and symbol with PDK devices, matching layout cell, testbench.", pdks, true, {}, {}},
      TemplateOption{"std-cell", "Standard-cell block", "Rows, rails, wells and taps from the PDK's library site.",
                     pdks, false, "round 2", {}},
      TemplateOption{"shuttle", "Shuttle", "A submission folder for a shuttle program of this PDK.", pdks, false,
                     "round 2", {}},
  };
}

NewProjectWizardWindow::NewProjectWizardWindow(ScreenContext& ctx, operations::RunLine run, ListTemplates templates)
    : ctx_(ctx), run_(std::move(run)), templates_(std::move(templates)), window_(ctx) {}

std::vector<PdkOption> NewProjectWizardWindow::read_pdks() const {
  std::map<std::string, std::vector<pdk::InstalledVersion>> by_variant;
  if (pdk::PdkManager* manager = ctx_.core.pdk_manager(); manager != nullptr) {
    auto installed = manager->installed();
    if (installed.ok()) {
      for (pdk::InstalledVersion& version : installed.value()) by_variant[version.variant].push_back(std::move(version));
    }
  }
  std::vector<PdkOption> pdks;
  for (const std::string_view name : kBuiltinPdks) {
    PdkOption option{std::string{name}, {}, false};
    std::vector<pdk::InstalledVersion>& versions = by_variant[option.name];
    std::sort(versions.begin(), versions.end(), [](const pdk::InstalledVersion& a, const pdk::InstalledVersion& b) {
      return a.version.commit_date > b.version.commit_date;
    });
    for (const pdk::InstalledVersion& v : versions) option.versions.push_back(v.version.hash);
    pdks.push_back(std::move(option));
  }
  return pdks;
}

WizardInputs NewProjectWizardWindow::read_inputs() const {
  WizardInputs inputs;
  inputs.templates = templates_ ? templates_() : builtin_template_options();
  inputs.pdks = read_pdks();
  inputs.parent = home_folder();
  inputs.probe = probe_folder;
  return inputs;
}

void NewProjectWizardWindow::open() {
  if (!window_.open("New Project", kWidth, kHeight, [this] { window_.request_close(); })) return;
  model_.emplace(read_inputs());
  pdk_selected_ = -1;
  build();
  update();
}

void NewProjectWizardWindow::build() {
  ui::Box column = ui::Box::vertical();
  column.set_padding(kPad, kPad, kPad, kPad);
  column.set_spacing(10.0F);
  add_stepper(column);
  add_template_page(column);
  add_pdk_page(column);
  add_location_page(column);
  add_settings_page(column);
  add_review_page(column);
  error_.emplace(ui::Label::create({}));
  error_->set_wrap(true);
  error_->set_font_size(12.0F);
  error_->set_color(ctx_.tokens().danger_text);
  column.add(*error_);
  add_footer(column);
  column.set_accessible_name("New Project");
  window_.window()->set_content(column);
}

void NewProjectWizardWindow::add_stepper(ui::Box& column) {
  ui::Box row = operations::button_row();
  step_labels_.clear();
  for (std::size_t i = 0; i < kWizardStepLabels.size(); ++i) {
    step_labels_.push_back(ui::Label::create(kWizardStepLabels.at(i)));
    step_labels_.back().set_font_size(12.0F);
    row.add(step_labels_.back(), 1.0F);
  }
  column.add(row);
}

void NewProjectWizardWindow::add_template_page(ui::Box& column) {
  pages_[0].emplace(ui::Box::vertical());
  ui::Box filter = operations::button_row();
  for (const std::string_view pdk : kBuiltinPdks) {
    auto button = ui::Button::create(pdk, false);
    button->on_click([this, pdk] {
      model_->set_pdk_filter(pdk);
      update();
    });
    filter.add(*button);
    filter_buttons_.push_back(std::move(button));
  }
  pages_[0]->add(filter);
  template_table_ = ui::Table::create();
  template_table_->add_column("Template", 170.0F, 0.0F, false);
  template_table_->add_column("Description", 300.0F, 1.0F, false);
  template_table_->set_ellipsize(true);
  template_table_->on_select([this](int row) {
    if (row >= 0 && static_cast<std::size_t>(row) < template_rows_.size()) {
      model_->choose_template(template_rows_[static_cast<std::size_t>(row)]->id);
    }
    update();
  });
  pages_[0]->add(*template_table_, 1.0F);
  column.add(*pages_[0], 1.0F);
}

void NewProjectWizardWindow::add_pdk_page(ui::Box& column) {
  pages_[1].emplace(ui::Box::vertical());
  pdk_table_ = ui::Table::create();
  pdk_table_->add_column("PDK", 140.0F, 0.0F, false);
  pdk_table_->add_column("Version", 300.0F, 1.0F, false);
  pdk_table_->add_column("Status", 110.0F, 0.0F, false);
  pdk_table_->on_select([this](int row) {
    pdk_selected_ = row;
    if (row >= 0 && static_cast<std::size_t>(row) < pdk_rows_.size()) {
      const auto& [pdk, version] = pdk_rows_[static_cast<std::size_t>(row)];
      model_->choose_pdk(pdk, version);
    }
    update();
  });
  pages_[1]->add(*pdk_table_, 1.0F);
  install_ = ui::Button::create("Install", false);
  install_->on_click([this] { install_selected_pdk(); });
  pages_[1]->add(*install_);
  column.add(*pages_[1], 1.0F);
}

void NewProjectWizardWindow::add_location_page(ui::Box& column) {
  pages_[2].emplace(ui::Box::vertical());
  pages_[2]->set_spacing(8.0F);
  pages_[2]->add(operations::caption_label(ctx_, "NAME"));
  name_ = ui::TextInput::create("Project name, also the top cell");
  name_->set_font(ctx_.runtime.mono_font());
  name_->on_change([this](std::string text) {
    model_->set_name(text);
    if (!model_->form().folder_edited) folder_->set_text(model_->form().folder);
    update();
  });
  pages_[2]->add(*name_);
  pages_[2]->add(operations::body_label(
      ctx_, "Letters, digits and _; starts with a letter; at most 64. Also the top cell name."));
  pages_[2]->add(operations::caption_label(ctx_, "FOLDER"));
  ui::Box row = operations::button_row();
  folder_ = ui::TextInput::create("Absent or empty folder");
  folder_->set_font(ctx_.runtime.mono_font());
  folder_->on_change([this](std::string text) {
    model_->set_folder(text);
    update();
  });
  choose_ = ui::Button::create("Choose…", false);
  choose_->on_click([this] { choose_folder(); });
  row.add(*folder_, 1.0F);
  row.add(*choose_);
  pages_[2]->add(row);
  column.add(*pages_[2], 1.0F);
}

void NewProjectWizardWindow::add_settings_page(ui::Box& column) {
  pages_[3].emplace(ui::Box::vertical());
  pages_[3]->set_spacing(8.0F);
  pages_[3]->add(operations::caption_label(ctx_, "UNITS"));
  ui::Box units = operations::button_row();
  for (std::size_t i = 0; i < kUnitChoices.size(); ++i) {
    unit_buttons_.at(i) = ui::Button::create(kUnitChoices.at(i), false);
    unit_buttons_.at(i)->on_click([this, i] {
      model_->set_units(kUnitChoices.at(i));
      update();
    });
    units.add(*unit_buttons_.at(i));
  }
  pages_[3]->add(units);
  magic_compat_ = ui::CheckBox::create("magic-compat: behave exactly like Magic 8.3");
  magic_compat_->set_checked(true);
  magic_compat_->on_toggle([this](bool on) {
    model_->set_magic_compat(on);
    update();
  });
  pages_[3]->add(*magic_compat_);
  pages_[3]->add(operations::caption_label(ctx_, "AGENT PROVIDER"));
  agent_ = ui::ComboBox::create({std::string{kNoAgent}});
  agent_->set_selected(0);
  pages_[3]->add(*agent_);
  pages_[3]->add(operations::body_label(ctx_, "The AI agent is off unless you choose a provider."));
  column.add(*pages_[3], 1.0F);
}

void NewProjectWizardWindow::add_review_page(ui::Box& column) {
  pages_[4].emplace(ui::Box::vertical());
  pages_[4]->set_spacing(8.0F);
  pages_[4]->add(operations::caption_label(ctx_, "WRITES"));
  files_.emplace(ui::Label::create({}));
  files_->set_font(ctx_.runtime.mono_font());
  files_->set_font_size(11.5F);
  pages_[4]->add(*files_);
  pages_[4]->add(operations::caption_label(ctx_, "COMMAND"));
  command_.emplace(ui::Label::create({}));
  command_->set_font(ctx_.runtime.mono_font());
  command_->set_font_size(12.0F);
  command_->set_wrap(true);
  command_->set_selectable(true);
  command_->set_accessible_name("The command Create issues");
  pages_[4]->add(*command_);
  column.add(*pages_[4], 1.0F);
}

void NewProjectWizardWindow::add_footer(ui::Box& column) {
  ui::Box row = operations::button_row();
  cancel_ = ui::Button::create("Cancel", false);
  cancel_->on_click([this] { window_.request_close(); });
  back_ = ui::Button::create("Back", false);
  back_->on_click([this] {
    model_->back();
    update();
  });
  next_ = ui::Button::create("Next", true);
  next_->on_click([this] {
    model_->next();
    update();
  });
  create_ = ui::Button::create("Create", true);
  create_->on_click([this] {
    create();
    update();
  });
  row.add(*cancel_);
  row.add(ui::Label::create({}), 1.0F);
  row.add(*back_);
  row.add(*next_);
  row.add(*create_);
  column.add(row);
}

void NewProjectWizardWindow::install_selected_pdk() {
  if (pdk_selected_ < 0 || static_cast<std::size_t>(pdk_selected_) >= pdk_rows_.size()) return;
  const std::optional<std::string> line = model_->install_line(pdk_rows_[static_cast<std::size_t>(pdk_selected_)].first);
  if (!line || !run_) return;
  const cmd::CommandResult result = run_(*line);
  if (!result.ok()) model_->finish(false, operations::command_errors(result));
  model_->set_pdks(read_pdks());
  update();
}

void NewProjectWizardWindow::choose_folder() {
  ui::FileDialogOptions options;
  options.save = true;
  options.title = "Project Folder";
  options.file_name = model_->form().name;
  if (const std::optional<std::string> path = ui::file_dialog(window_.window()->id(), options)) {
    model_->set_folder(*path);
    folder_->set_text(*path);
  }
}

void NewProjectWizardWindow::create() {
  const std::optional<std::string> line = model_->create();
  if (!line || !run_) return;
  update();
  const cmd::CommandResult result = run_(*line);
  model_->finish(result.ok(), operations::command_errors(result));
  if (model_->done()) window_.request_close();
}

void NewProjectWizardWindow::update_lists() {
  template_rows_ = model_->templates_shown();
  template_table_->set_rows(static_cast<int>(template_rows_.size()), [rows = template_rows_](int row, int column) {
    const TemplateOption& option = *rows.at(static_cast<std::size_t>(row));
    if (column == 0) return option.available ? option.title : option.title + " (" + option.unavailable_reason + ")";
    return option.description;
  });
  pdk_rows_.clear();
  for (const PdkOption* option : model_->pdks_shown()) {
    if (option->versions.empty()) pdk_rows_.emplace_back(option->name, std::string{});
    for (const std::string& version : option->versions) pdk_rows_.emplace_back(option->name, version);
  }
  pdk_table_->set_rows(static_cast<int>(pdk_rows_.size()), [rows = pdk_rows_](int row, int column) {
    const auto& [pdk, version] = rows.at(static_cast<std::size_t>(row));
    if (column == 0) return pdk;
    if (column == 1) return version.empty() ? std::string{"—"} : version;
    return version.empty() ? std::string{"not installed"} : std::string{"installed"};
  });
}

void NewProjectWizardWindow::update() {
  if (!model_ || !next_) return;
  const WizardView view = model_->view();
  for (std::size_t i = 0; i < step_labels_.size(); ++i) {
    step_labels_[i].set_text(step_text(view, i));
    step_labels_[i].set_color(static_cast<int>(i) == view.step ? ctx_.tokens().text_primary : ctx_.tokens().text_tertiary);
    pages_.at(i)->set_visible(static_cast<int>(i) == view.step);
  }
  update_lists();
  install_->set_enabled(pdk_selected_ >= 0 && static_cast<std::size_t>(pdk_selected_) < pdk_rows_.size() &&
                        pdk_rows_[static_cast<std::size_t>(pdk_selected_)].second.empty());
  for (std::size_t i = 0; i < unit_buttons_.size(); ++i) {
    unit_buttons_.at(i)->set_primary(model_->form().units == kUnitChoices.at(i));
  }
  files_->set_text(join_lines(view.files));
  command_->set_text(view.command);
  error_->set_text(view.failure.empty() ? view.error : view.failure);
  back_->set_enabled(view.can_back);
  const bool review = view.step == static_cast<int>(WizardStep::review);
  next_->set_visible(!review);
  create_->set_visible(review);
  next_->set_enabled(view.can_next);
  create_->set_enabled(view.can_next);
  for (std::size_t i = 0; i < filter_buttons_.size(); ++i) {
    filter_buttons_[i]->set_primary(model_->form().pdk_filter == kBuiltinPdks.at(i));
  }
}

}  // namespace hefesto::shell::onboarding
