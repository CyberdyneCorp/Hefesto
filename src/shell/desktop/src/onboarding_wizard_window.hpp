// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The New Project wizard window, File > "New Project…" (board
// docs/design/mockups/Onboarding.dc.html pins 1-7; model
// onboarding_wizard_model.hpp; openspec/changes/m13-operations task 15.3).
// One utility window with the stepper, one page per step, the inline
// error, and Cancel / Back / Next (Create on Review). The PDK list comes
// from the session's PDK manager (installed versions, newest first), the
// templates from `templates` (the template registry), the folder state
// from the file system. Install and Create run their console lines
// (`pdk install <name>`, `project new …`) through `run`, so they are
// echoed in the console like typed commands.
//
// Owner: SHELL (openspec/changes/m13-operations/design.md D3).

#pragma once

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "onboarding_wizard_model.hpp"
#include "ops_window_support.hpp"

namespace hefesto::shell::onboarding {

/// The templates the registry offers (ops::templates::Registry).
using ListTemplates = std::function<std::vector<TemplateOption>()>;

/// The round-1 built-in kinds of Q-TAPEOUT-149 for the three PDKs, with the
/// round-2 kinds listed disabled; used until the registry is bound.
[[nodiscard]] std::vector<TemplateOption> builtin_template_options();

class NewProjectWizardWindow {
 public:
  NewProjectWizardWindow(ScreenContext& ctx, operations::RunLine run, ListTemplates templates);

  void open();
  void sync() { window_.sync(); }
  [[nodiscard]] bool is_open() const noexcept { return window_.is_open(); }

 private:
  [[nodiscard]] WizardInputs read_inputs() const;
  [[nodiscard]] std::vector<PdkOption> read_pdks() const;
  void build();
  void add_stepper(ui::Box& column);
  void add_template_page(ui::Box& column);
  void add_pdk_page(ui::Box& column);
  void add_location_page(ui::Box& column);
  void add_settings_page(ui::Box& column);
  void add_review_page(ui::Box& column);
  void add_footer(ui::Box& column);
  void install_selected_pdk();
  void choose_folder();
  void create();
  void update();
  void update_lists();

  ScreenContext& ctx_;
  operations::RunLine run_;
  ListTemplates templates_;
  operations::OpsWindow window_;
  std::optional<NewProjectWizardModel> model_;
  std::vector<const TemplateOption*> template_rows_;
  std::vector<std::pair<std::string, std::string>> pdk_rows_;  // (pdk, version); version empty: not installed
  int pdk_selected_ = -1;

  std::vector<ui::Label> step_labels_;
  std::array<std::optional<ui::Box>, 5> pages_;
  std::vector<std::unique_ptr<ui::Button>> filter_buttons_;
  std::unique_ptr<ui::Table> template_table_;
  std::unique_ptr<ui::Table> pdk_table_;
  std::unique_ptr<ui::Button> install_;
  std::unique_ptr<ui::TextInput> name_;
  std::unique_ptr<ui::TextInput> folder_;
  std::unique_ptr<ui::Button> choose_;
  std::array<std::unique_ptr<ui::Button>, 4> unit_buttons_;
  std::unique_ptr<ui::CheckBox> magic_compat_;
  std::unique_ptr<ui::ComboBox> agent_;
  std::optional<ui::Label> files_;
  std::optional<ui::Label> command_;
  std::optional<ui::Label> error_;
  std::unique_ptr<ui::Button> cancel_;
  std::unique_ptr<ui::Button> back_;
  std::unique_ptr<ui::Button> next_;
  std::unique_ptr<ui::Button> create_;  // Next on Review (Raven buttons keep their text)
};

}  // namespace hefesto::shell::onboarding
