// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Export for Shuttle wizard's view model
// (openspec/changes/m13-tapeout-shuttle task 10.2). See the header.
//
// Owner: SHELL.

#include "shuttle_wizard_model.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <filesystem>
#include <utility>

#include "hefesto/shell/menu_bar_model.hpp"
#include "hefesto/tapeout/shuttle/meta/tinytapeout/info_yaml.hpp"
#include "hefesto/tapeout/shuttle/package/fs/target.hpp"
#include "hefesto/tapeout/shuttle/package/views/assemble.hpp"

namespace hefesto::shell {

namespace {

namespace yaml = shuttle::yaml;

constexpr std::array<std::string_view, 5> kTitles = {"Program", "Design", "Metadata", "Checks", "Export"};

std::string join(const std::vector<std::string>& items, std::string_view separator) {
  std::string out;
  for (const std::string& item : items) {
    out += (out.empty() ? "" : std::string{separator}) + item;
  }
  return out;
}

std::string layer_names(const std::vector<shuttle::LayerRef>& refs) {
  std::vector<std::string> names;
  for (const shuttle::LayerRef& r : refs) {
    names.push_back(!r.name.empty() ? r.name
                                    : std::to_string(r.layer.value_or(0)) + "/" + std::to_string(r.datatype.value_or(0)));
  }
  return names.empty() ? std::string{"none"} : join(names, ", ");
}

bool profile_for_variant(const shuttle::ProgramProfile& p, const std::string& variant) {
  return variant.empty() || p.pdk.variants.empty() ||
         std::find(p.pdk.variants.begin(), p.pdk.variants.end(), variant) != p.pdk.variants.end();
}

ShuttleProgramRow row_of(const ShuttleWizardProfile& entry, const std::string& variant) {
  const shuttle::ProgramProfile& p = entry.profile;
  ShuttleProgramRow row{p.id, p.title, std::to_string(p.version), join(p.pdk.variants, ", "),
                        std::string{shuttle::origin_name(entry.ref.origin)}, p.verification.last_confirmed, p.notes,
                        true, {}};
  if (!profile_for_variant(p, variant)) {
    row.enabled = false;
    row.disabled_reason = "for " + row.pdk + "; this project uses " + variant;
  }
  return row;
}

bool top_follows_rule(const shuttle::TopRule& rule, const std::string& top) {
  switch (rule.kind) {
    case shuttle::TopRule::Kind::literal:
      return rule.literals.empty() || std::find(rule.literals.begin(), rule.literals.end(), top) != rule.literals.end();
    case shuttle::TopRule::Kind::pattern:
      return shuttle::glob_match(rule.pattern, top);
    case shuttle::TopRule::Kind::from_field:
      return true;  // the metadata field names it (IHP top_cell_name)
  }
  return true;
}

std::string micron(double value) {
  std::array<char, 32> buffer{};
  std::snprintf(buffer.data(), buffer.size(), "%.3f", value);
  return buffer.data();
}

/// The `project.*` and `pinout.*` scalars of the metadata file, dotted.
void collect_fields(const yaml::Node& node, const std::string& prefix, std::vector<ShuttleMetadataField>& out) {
  for (std::size_t i = 0; i < node.keys.size(); ++i) {
    const yaml::Node& child = node.children[i];
    const std::string key = prefix.empty() ? node.keys[i] : prefix + "." + node.keys[i];
    if (child.kind == yaml::NodeKind::mapping) {
      collect_fields(child, key, out);
    } else if (child.kind != yaml::NodeKind::sequence) {
      out.push_back(ShuttleMetadataField{key, child.value});
    }
  }
}

yaml::Path dotted(const std::string& key) {
  yaml::Path path;
  std::size_t at = 0;
  while (at <= key.size()) {
    const std::size_t dot = std::min(key.find('.', at), key.size());
    path.emplace_back(key.substr(at, dot - at));
    at = dot + 1;
  }
  return path;
}

bool plain_word(std::string_view text) {
  return !text.empty() && std::none_of(text.begin(), text.end(), [](char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '"' || c == '{' || c == '}' || c == '[' || c == ']' ||
           c == '$' || c == '\\' || c == ';';
  });
}

}  // namespace

void add_export_shuttle_item(MenuBarView& view, bool window_ready) {
  for (MenuBarMenu& menu : view.menus) {
    if (menu.pdk || menu.title != "File") continue;
    auto at = std::find_if(menu.items.begin(), menu.items.end(),
                           [](const MenuBarItem& i) { return i.label == kExportImageLabel; });
    if (at == menu.items.end()) {
      at = std::find_if(menu.items.begin(), menu.items.end(), [](const MenuBarItem& i) { return i.label == "Write GDS"; });
    }
    MenuBarItem item;
    item.label = std::string{kExportShuttleLabel};
    item.script = std::string{kExportShuttleScript};
    item.enabled = window_ready;
    item.tooltip = window_ready ? std::string{} : std::string{kExportShuttleTooltip};
    menu.items.insert(at == menu.items.end() ? at : at + 1, std::move(item));
    return;
  }
}

std::string_view shuttle_step_title(ShuttleStep step) noexcept {
  return kTitles.at(static_cast<std::size_t>(step));
}

std::string shuttle_tcl_word(std::string_view text) {
  if (plain_word(text)) {
    return std::string{text};
  }
  const bool braces_hold = std::none_of(text.begin(), text.end(), [](char c) { return c == '{' || c == '}' || c == '\\'; });
  if (braces_hold) {
    return "{" + std::string{text} + "}";
  }
  std::string out;
  for (const char c : text) {
    if (std::string_view{" \t\"{}[]$\\;"}.find(c) != std::string_view::npos) {
      out += '\\';
    }
    out += c == '\n' ? std::string{"\\n"} : std::string(1, c);
  }
  return out;
}

ShuttleWizardModel::ShuttleWizardModel(ShuttleWizardInput input, ShuttleCommandRunner runner)
    : input_(std::move(input)), runner_(std::move(runner)) {
  for (const ShuttleWizardProfile& entry : input_.profiles) {
    rows_.push_back(row_of(entry, input_.pdk_variant));
  }
  const auto first = std::find_if(rows_.begin(), rows_.end(), [](const ShuttleProgramRow& r) { return r.enabled; });
  if (first != rows_.end()) {
    select_program(static_cast<std::size_t>(first - rows_.begin()));
  }
}

const shuttle::ProgramProfile* ShuttleWizardModel::profile() const {
  return selected_ ? &input_.profiles[*selected_].profile : nullptr;
}

// --- navigation -----------------------------------------------------------------

std::vector<ShuttleWizardError> ShuttleWizardModel::errors_of(ShuttleStep step) const {
  switch (step) {
    case ShuttleStep::program:
      return profile() == nullptr ? std::vector<ShuttleWizardError>{{"", "choose a program"}}
                                  : std::vector<ShuttleWizardError>{};
    case ShuttleStep::design:
      return design_errors();
    case ShuttleStep::metadata:
      return metadata_errors_;
    case ShuttleStep::checks:
      return {};  // informative: the readiness summary lists the blocking items
    case ShuttleStep::export_package:
      return folder_errors();
  }
  return {};
}

std::vector<ShuttleWizardError> ShuttleWizardModel::step_errors() const {
  return errors_of(step_);
}

bool ShuttleWizardModel::next_enabled() const {
  return step_ != ShuttleStep::export_package && errors_of(step_).empty();
}

bool ShuttleWizardModel::next() {
  if (!next_enabled()) {
    return false;
  }
  step_ = static_cast<ShuttleStep>(static_cast<std::uint8_t>(step_) + 1);
  return true;
}

void ShuttleWizardModel::back() {
  if (back_enabled()) {
    step_ = static_cast<ShuttleStep>(static_cast<std::uint8_t>(step_) - 1);
  }
}

// --- 1. Program -----------------------------------------------------------------

bool ShuttleWizardModel::select_program(std::size_t index) {
  if (index >= rows_.size() || !rows_[index].enabled) {
    return false;
  }
  selected_ = index;
  program_changed();
  return true;
}

void ShuttleWizardModel::program_changed() {
  const shuttle::ProgramProfile& p = *profile();
  top_ = p.top.kind == shuttle::TopRule::Kind::literal && !p.top.literals.empty() ? p.top.literals.front()
                                                                                   : p.top.default_name;
  slot_ = p.slots.empty() ? std::string{} : p.slots.front().name;
  edited_.clear();
  metadata_.reset();
  if (p.metadata && p.metadata->kind == shuttle::MetadataKind::tinytapeout_info_yaml && !input_.metadata_text.empty()) {
    auto parsed = yaml::parse(input_.metadata_text);
    if (parsed) {
      metadata_ = std::move(parsed).value();
    }
  }
  validate_metadata();
  signoff_ = shuttle::not_run_summary(p, "sign-off has not run for this export yet");
  signoff_note_ = signoff_.reason;
  inspect_folder();
}

// --- 2. Design ------------------------------------------------------------------

void ShuttleWizardModel::set_top(std::string top) {
  top_ = std::move(top);
  validate_metadata();
}

void ShuttleWizardModel::set_slot(std::string slot) {
  slot_ = std::move(slot);
  validate_metadata();
}

std::string ShuttleWizardModel::expected_top() const {
  const shuttle::ProgramProfile* p = profile();
  if (p == nullptr) {
    return {};
  }
  switch (p->top.kind) {
    case shuttle::TopRule::Kind::literal:
      return join(p->top.literals, " or ");
    case shuttle::TopRule::Kind::pattern:
      return p->top.pattern;
    case shuttle::TopRule::Kind::from_field:
      return "the " + p->top.from_field + " field";
  }
  return {};
}

std::vector<std::string> ShuttleWizardModel::slot_names() const {
  std::vector<std::string> names;
  if (const shuttle::ProgramProfile* p = profile()) {
    for (const shuttle::Slot& s : p->slots) {
      names.push_back(s.name);
    }
  }
  return names;
}

std::string ShuttleWizardModel::die_area() const {
  const shuttle::ProgramProfile* p = profile();
  if (p == nullptr) {
    return {};
  }
  const auto it = std::find_if(p->slots.begin(), p->slots.end(), [this](const shuttle::Slot& s) { return s.name == slot_; });
  if (it == p->slots.end()) {
    return {};
  }
  if (it->width_um && it->height_um) {
    return micron(*it->width_um) + " × " + micron(*it->height_um) + " µm";
  }
  return it->template_def ? "from " + *it->template_def : it->generator.value_or("");
}

std::string ShuttleWizardModel::forbidden_layers() const {
  return profile() == nullptr ? std::string{} : layer_names(profile()->layers.forbidden);
}

std::string ShuttleWizardModel::pin_layers() const {
  return profile() == nullptr ? std::string{} : layer_names(profile()->layers.pin_layers);
}

std::vector<ShuttleWizardError> ShuttleWizardModel::design_errors() const {
  const shuttle::ProgramProfile* p = profile();
  std::vector<ShuttleWizardError> errors;
  if (p == nullptr) {
    return errors;
  }
  if (top_.empty() || !top_follows_rule(p->top, top_)) {
    errors.push_back({"", "the top cell must be named " + expected_top()});
  }
  const bool has_cell = std::find(input_.cells.begin(), input_.cells.end(), top_) != input_.cells.end();
  if (!top_.empty() && !has_cell && p->top.kind != shuttle::TopRule::Kind::literal) {
    errors.push_back({"", "cell " + top_ + " is not in the layout"});
  }
  const std::vector<std::string> slots = slot_names();
  if (!slots.empty() && std::find(slots.begin(), slots.end(), slot_) == slots.end()) {
    errors.push_back({"", "choose a slot: " + join(slots, ", ")});
  }
  return errors;
}

// --- 3. Metadata ----------------------------------------------------------------

bool ShuttleWizardModel::has_metadata() const {
  return metadata_.has_value();
}

std::vector<ShuttleMetadataField> ShuttleWizardModel::metadata_fields() const {
  std::vector<ShuttleMetadataField> fields;
  if (metadata_) {
    collect_fields(metadata_->root(), "", fields);
  }
  return fields;
}

bool ShuttleWizardModel::set_metadata(const std::string& key, const std::string& value) {
  if (!metadata_) {
    return false;
  }
  const yaml::Path path = dotted(key);
  if (auto set = metadata_->set(path, yaml::typed_scalar(metadata_->get(path), value)); !set) {
    metadata_errors_.insert(metadata_errors_.begin(), ShuttleWizardError{set.error().code, set.error().text});
    return false;
  }
  edited_[key] = value;
  validate_metadata();
  return true;
}

void ShuttleWizardModel::validate_metadata() {
  metadata_errors_.clear();
  const shuttle::ProgramProfile* p = profile();
  if (p == nullptr || !p->metadata || p->metadata->kind != shuttle::MetadataKind::tinytapeout_info_yaml) {
    return;
  }
  if (!metadata_) {
    metadata_errors_.push_back({"", p->metadata->path + " is missing or cannot be read in " + input_.project_dir});
    return;
  }
  shuttle::tt::ValidateOptions options;
  options.gds_file = top_;
  for (const diag::Diagnostic& d : shuttle::tt::validate(shuttle::tt::InfoYaml::from(*metadata_), *p, options)) {
    metadata_errors_.push_back({d.code, d.text});
  }
}

// --- 4. Checks ------------------------------------------------------------------

void ShuttleWizardModel::set_signoff(const shuttle::SignoffSummary& summary) {
  signoff_ = summary;
  signoff_note_ = summary.reason;
}

std::vector<ShuttleCheckRow> ShuttleWizardModel::check_rows() const {
  std::vector<ShuttleCheckRow> rows;
  for (const shuttle::SignoffItem& item : signoff_.items) {
    rows.push_back(ShuttleCheckRow{item.program_name, std::string{shuttle::check_result_name(item.result)},
                                   item.severity == shuttle::CheckSeverity::error ? "error" : "warning", item.stale});
  }
  return rows;
}

// --- 5. Export ------------------------------------------------------------------

void ShuttleWizardModel::set_folder(std::string folder) {
  folder_ = std::move(folder);
  inspect_folder();
}

void ShuttleWizardModel::inspect_folder() {
  folder_kind_.clear();
  folder_error_.reset();
  if (folder_.empty() || profile() == nullptr) {
    return;
  }
  auto info = shuttle::inspect_target_info(std::filesystem::path{folder_}, *profile());
  if (!info) {
    folder_error_ = ShuttleWizardError{info.error().code, info.error().text};
    return;
  }
  folder_kind_ = std::string{shuttle::target_kind_name(info.value().kind)};
}

std::vector<ShuttleWizardError> ShuttleWizardModel::folder_errors() const {
  if (folder_error_) {
    return {*folder_error_};
  }
  if (folder_.empty()) {
    return {{"", "choose the package folder"}};
  }
  return {};
}

bool ShuttleWizardModel::export_enabled() const {
  for (const ShuttleStep s : {ShuttleStep::program, ShuttleStep::design, ShuttleStep::metadata,
                              ShuttleStep::export_package}) {
    if (!errors_of(s).empty()) {
      return false;
    }
  }
  return true;
}

std::string ShuttleWizardModel::export_command() const {
  if (!export_enabled()) {
    return {};
  }
  std::string line = "shuttle export " + shuttle_tcl_word(profile()->id) + " " + shuttle_tcl_word(folder_) + " -top " +
                     shuttle_tcl_word(top_);
  if (!slot_.empty()) {
    line += " -slot " + shuttle_tcl_word(slot_);
  }
  if (zip_) {
    line += " -zip " + shuttle_tcl_word(folder_ + ".zip");
  }
  if (!input_.project_dir.empty()) {
    line += " -project " + shuttle_tcl_word(input_.project_dir);
  }
  if (!input_.pdk_pin.empty()) {
    line += " -pdk " + shuttle_tcl_word(input_.pdk_pin);
  }
  return line;
}

std::vector<std::string> ShuttleWizardModel::export_commands() const {
  std::vector<std::string> lines;
  if (!export_enabled()) {
    return lines;
  }
  for (const auto& [key, value] : edited_) {
    lines.push_back("shuttle metadata " + shuttle_tcl_word(profile()->id) + " " +
                    shuttle_tcl_word(input_.project_dir) + " set " + shuttle_tcl_word(key) + " " +
                    shuttle_tcl_word(value));
  }
  lines.push_back(export_command());
  return lines;
}

bool ShuttleWizardModel::run_export() {
  const std::vector<std::string> lines = export_commands();
  if (lines.empty() || !runner_) {
    return false;
  }
  for (const std::string& line : lines) {
    if (!runner_(line)) {
      return false;
    }
  }
  exported_ = true;
  return true;
}

void ShuttleWizardModel::set_summary(std::vector<std::string> lines) {
  summary_ = std::move(lines);
}

std::string ShuttleWizardModel::summary_text() const {
  return join(summary_, "\n");
}

std::string ShuttleWizardModel::reveal_path() const {
  return exported_ ? folder_ : std::string{};
}

}  // namespace hefesto::shell
