// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The New Project wizard's view model (onboarding_wizard_model.hpp).
// Owner: SHELL.

#include "onboarding_wizard_model.hpp"

#include <algorithm>
#include <utility>

namespace hefesto::shell::onboarding {

namespace {

constexpr std::size_t kMaxNameLength = 64;
constexpr std::string_view kTclSpecial = " \t\n\"$[];{}\\";

bool ascii_letter(char c) noexcept { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }
bool ascii_digit(char c) noexcept { return c >= '0' && c <= '9'; }

std::string replace_all(std::string text, std::string_view from, std::string_view to) {
  for (std::size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size())) {
    text.replace(at, from.size(), to);
  }
  return text;
}

std::string base_name(const std::string& folder) {
  const std::size_t slash = folder.find_last_of('/');
  return slash == std::string::npos ? folder : folder.substr(slash + 1);
}

bool contains(const std::vector<std::string>& list, std::string_view value) {
  return std::find(list.begin(), list.end(), value) != list.end();
}

}  // namespace

bool valid_project_name(std::string_view name) noexcept {
  if (name.empty() || name.size() > kMaxNameLength || !ascii_letter(name.front())) return false;
  return std::all_of(name.begin(), name.end(), [](char c) { return ascii_letter(c) || ascii_digit(c) || c == '_'; });
}

std::string tcl_word(std::string_view text) {
  if (!text.empty() && text.find_first_of(kTclSpecial) == std::string_view::npos) return std::string{text};
  if (text.find_first_of("{}\\") == std::string_view::npos) return "{" + std::string{text} + "}";
  std::string word;
  for (const char c : text) {
    if (kTclSpecial.find(c) != std::string_view::npos) word += '\\';
    word += c;
  }
  return word;
}

NewProjectWizardModel::NewProjectWizardModel(WizardInputs inputs) : inputs_(std::move(inputs)) {
  if (!inputs_.pdks.empty()) form_.pdk_filter = inputs_.pdks.front().name;
}

std::vector<const TemplateOption*> NewProjectWizardModel::templates_shown() const {
  std::vector<const TemplateOption*> shown;
  for (const TemplateOption& option : inputs_.templates) {
    if (form_.pdk_filter.empty() || contains(option.pdks, form_.pdk_filter)) shown.push_back(&option);
  }
  return shown;
}

void NewProjectWizardModel::set_pdk_filter(std::string_view pdk) {
  form_.pdk_filter = std::string{pdk};
  const TemplateOption* chosen = chosen_template();
  if (chosen != nullptr && !contains(chosen->pdks, pdk)) form_.template_id.clear();
}

void NewProjectWizardModel::choose_template(std::string_view id) {
  const auto it = std::find_if(inputs_.templates.begin(), inputs_.templates.end(),
                               [id](const TemplateOption& option) { return option.id == id; });
  if (it == inputs_.templates.end() || !it->available) return;
  form_.template_id = it->id;
  if (form_.pdk.empty() || !contains(it->pdks, form_.pdk)) choose_pdk(form_.pdk_filter);
}

std::vector<const PdkOption*> NewProjectWizardModel::pdks_shown() const {
  std::vector<const PdkOption*> shown;
  const TemplateOption* chosen = chosen_template();
  for (const PdkOption& option : inputs_.pdks) {
    if (chosen == nullptr || contains(chosen->pdks, option.name)) shown.push_back(&option);
  }
  return shown;
}

void NewProjectWizardModel::choose_pdk(std::string_view pdk, std::string_view version) {
  const PdkOption* option = find_pdk(pdk);
  form_.pdk = option != nullptr ? option->name : std::string{};
  form_.version.clear();
  if (option == nullptr || option->versions.empty()) return;
  form_.version = contains(option->versions, version) ? std::string{version} : option->versions.front();
}

std::optional<std::string> NewProjectWizardModel::install_line(std::string_view pdk) const {
  const PdkOption* option = find_pdk(pdk);
  if (option == nullptr || !option->versions.empty() || option->installing) return std::nullopt;
  return "pdk install " + option->name;
}

void NewProjectWizardModel::set_pdks(std::vector<PdkOption> pdks) {
  inputs_.pdks = std::move(pdks);
  choose_pdk(form_.pdk, form_.version);
}

void NewProjectWizardModel::set_name(std::string_view name) {
  form_.name = std::string{name};
  if (!form_.folder_edited) form_.folder = inputs_.parent + "/" + form_.name;
}

void NewProjectWizardModel::set_folder(std::string_view folder) {
  form_.folder = std::string{folder};
  form_.folder_edited = true;
}

void NewProjectWizardModel::set_units(std::string_view units) {
  if (std::find(kUnitChoices.begin(), kUnitChoices.end(), units) != kUnitChoices.end()) form_.units = std::string{units};
}

void NewProjectWizardModel::set_agent(std::string_view agent) {
  if (agent == kNoAgent || contains(inputs_.agents, agent)) form_.agent = std::string{agent};
}

std::string NewProjectWizardModel::step_error(WizardStep step) const {
  switch (step) {
    case WizardStep::template_choice:
      return template_error();
    case WizardStep::pdk:
      return pdk_error();
    case WizardStep::location:
      return location_error();
    case WizardStep::settings:
      return settings_error();
    case WizardStep::review:
      break;
  }
  for (const WizardStep earlier : {WizardStep::template_choice, WizardStep::pdk, WizardStep::location}) {
    if (std::string error = step_error(earlier); !error.empty()) return error;
  }
  return {};
}

bool NewProjectWizardModel::next() {
  if (step_ == WizardStep::review || !can_next()) return false;
  failure_.clear();
  step_ = static_cast<WizardStep>(static_cast<int>(step_) + 1);
  return true;
}

bool NewProjectWizardModel::back() {
  if (step_ == WizardStep::template_choice || creating_) return false;
  failure_.clear();
  step_ = static_cast<WizardStep>(static_cast<int>(step_) - 1);
  return true;
}

std::vector<std::string> NewProjectWizardModel::files() const {
  std::vector<std::string> files;
  const TemplateOption* chosen = chosen_template();
  if (chosen == nullptr) return files;
  const std::string folder = base_name(form_.folder);
  files.push_back(folder + "/hefesto.project");
  for (const std::string& file : chosen->files) files.push_back(folder + "/" + replace_all(file, "{name}", form_.name));
  return files;
}

std::string NewProjectWizardModel::command() const {
  std::string pdk = form_.pdk;
  if (!form_.version.empty()) pdk += "@" + form_.version;
  return "project new -template " + tcl_word(form_.template_id) + " -pdk " + tcl_word(pdk) + options() + " " +
         tcl_word(form_.folder);
}

std::optional<std::string> NewProjectWizardModel::create() {
  if (step_ != WizardStep::review || !can_next()) return std::nullopt;
  creating_ = true;
  failure_.clear();
  return command();
}

void NewProjectWizardModel::finish(bool ok, std::string diagnostics) {
  creating_ = false;
  done_ = ok;
  failure_ = ok ? std::string{} : std::move(diagnostics);
}

WizardView NewProjectWizardModel::view() const {
  WizardView view;
  const auto current = static_cast<std::size_t>(step_);
  view.step = static_cast<int>(current);
  for (std::size_t i = 0; i < current; ++i) {
    const bool valid = step_error(static_cast<WizardStep>(i)).empty();
    view.step_done.at(i) = valid;
    view.step_error.at(i) = !valid;
  }
  // An untouched first field (no template chosen, no name typed) shows no error yet.
  const bool untouched = (step_ == WizardStep::template_choice && form_.template_id.empty()) ||
                         (step_ == WizardStep::location && form_.name.empty());
  view.error = untouched ? std::string{} : step_error(step_);
  view.step_error.at(current) = !view.error.empty() || !failure_.empty();
  view.can_back = step_ != WizardStep::template_choice && !creating_;
  view.can_next = can_next();
  view.next_label = step_ == WizardStep::review ? "Create" : "Next";
  if (step_ == WizardStep::review) {
    view.files = files();
    view.command = command();
  }
  view.creating = creating_;
  view.failure = failure_;
  return view;
}

const TemplateOption* NewProjectWizardModel::chosen_template() const {
  const auto it = std::find_if(inputs_.templates.begin(), inputs_.templates.end(),
                               [this](const TemplateOption& option) { return option.id == form_.template_id; });
  return it == inputs_.templates.end() ? nullptr : &*it;
}

const PdkOption* NewProjectWizardModel::find_pdk(std::string_view name) const {
  const auto it = std::find_if(inputs_.pdks.begin(), inputs_.pdks.end(),
                               [name](const PdkOption& option) { return option.name == name; });
  return it == inputs_.pdks.end() ? nullptr : &*it;
}

std::string NewProjectWizardModel::template_error() const {
  return chosen_template() == nullptr ? std::string{"Choose a template."} : std::string{};
}

std::string NewProjectWizardModel::pdk_error() const {
  const PdkOption* option = find_pdk(form_.pdk);
  if (option == nullptr) return "Choose a PDK.";
  if (option->versions.empty()) return option->name + " is not installed. Install it first.";
  const TemplateOption* chosen = chosen_template();
  if (chosen != nullptr && !contains(chosen->pdks, option->name)) return "The template does not support " + option->name + ".";
  return {};
}

std::string NewProjectWizardModel::location_error() const {
  if (!valid_project_name(form_.name)) {
    return "The name must start with a letter and use only letters, digits and _ (at most 64).";
  }
  return folder_error();
}

std::string NewProjectWizardModel::folder_error() const {
  if (form_.folder.empty() || form_.folder.front() != '/') return "Choose a folder.";
  const FolderState state = inputs_.probe ? inputs_.probe(form_.folder) : FolderState::absent;
  if (state == FolderState::not_empty) return "The folder " + form_.folder + " is not empty.";
  if (state == FolderState::not_a_folder) return form_.folder + " is a file, not a folder.";
  return {};
}

std::string NewProjectWizardModel::settings_error() const {
  if (form_.agent != kNoAgent && !contains(inputs_.agents, form_.agent)) return "Unknown agent provider " + form_.agent + ".";
  return {};
}

std::string NewProjectWizardModel::options() const {
  std::string text;
  if (form_.units != kUnitChoices[0]) text += " -units " + form_.units;
  if (!form_.magic_compat) text += " -magic-compat off";
  if (form_.agent != kNoAgent) text += " -agent " + tcl_word(form_.agent);
  return text;
}

}  // namespace hefesto::shell::onboarding
