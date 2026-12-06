// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Flow Designs list and the configuration editor (digital_flow_config_model.hpp).
// Owner: SHELL.

#include "hefesto/shell/digital_flow_config_model.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <string_view>
#include <utility>

namespace hefesto::shell::digital {

namespace {

std::string lower(std::string text) {
  std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return std::tolower(c); });
  return text;
}

std::string file_name(const std::string& path) {
  const std::size_t slash = path.find_last_of('/');
  return slash == std::string::npos ? path : path.substr(slash + 1);
}

bool is_tcl(const std::string& file) { return file.size() >= 4 && file.compare(file.size() - 4, 4, ".tcl") == 0; }

std::string first_line(const std::string& text) { return text.substr(0, text.find('\n')); }

bool is_decimal_text(std::string_view t, bool integer) {
  if (!t.empty() && (t.front() == '-' || t.front() == '+')) t.remove_prefix(1);
  bool digit = false;
  bool dot = false;
  for (const char c : t) {
    if (std::isdigit(static_cast<unsigned char>(c)) != 0) {
      digit = true;
    } else if (c == '.' && !dot && !integer) {
      dot = true;
    } else {
      return false;
    }
  }
  return digit;
}

bool enclosed(const std::string& t, char open, char close) {
  return t.size() >= 2 && t.front() == open && t.back() == close;
}

/// The check of one type; true when `t` fits.
bool fits(const CatalogueEntry& e, const std::string& t) {
  switch (e.type) {
    case KeyType::number:
      return is_decimal_text(t, false);
    case KeyType::integer:
      return is_decimal_text(t, true);
    case KeyType::boolean:
      return t == "true" || t == "false";
    case KeyType::list:
      return enclosed(t, '[', ']');
    case KeyType::dictionary:
      return enclosed(t, '{', '}');
    case KeyType::choice:
      return std::find(e.choices.begin(), e.choices.end(), t) != e.choices.end() ||
             std::find(e.choices.begin(), e.choices.end(), t.substr(1, t.size() >= 2 ? t.size() - 2 : 0)) !=
                 e.choices.end();
    case KeyType::path:
    case KeyType::string:
      return !t.empty();
    case KeyType::unknown:
      break;
  }
  return true;
}

std::string expected(const CatalogueEntry& e) {
  switch (e.type) {
    case KeyType::number:
      return "a number";
    case KeyType::integer:
      return "an integer";
    case KeyType::boolean:
      return "true or false";
    case KeyType::list:
      return "a list";
    case KeyType::dictionary:
      return "a dictionary";
    case KeyType::choice:
      return "one of the listed choices";
    default:
      return "a value";
  }
}

/// The Configuration column of a design row.
std::string config_text(const FlowDesign& d) {
  if (d.config_files.size() > 1) return std::to_string(d.config_files.size()) + " configurations";
  if (d.config_files.empty()) return "▲ no configuration";
  return file_name(d.config_files.front()) + (is_tcl(d.config_files.front()) ? " · read-only" : "");
}

/// The Status column of a design row.
std::string status_text(const FlowDesign& d) {
  if (d.run_active) return "◆ running";
  if (!d.last_state) return "never run";
  return run_state_mark(*d.last_state) + " " + run_state_text(*d.last_state) + " · " + d.last_run_tag;
}

bool has_row(const std::vector<ConfigRow>& rows, const std::string& key) {
  return std::any_of(rows.begin(), rows.end(), [&key](const ConfigRow& r) { return r.key == key; });
}

}  // namespace

// --- Flow Designs list -------------------------------------------------------------------------

void DigitalFlowDesignsModel::refresh() {
  designs_ = service_.list_designs();
  if (selected_ && selected() == nullptr) {
    selected_.reset();
    chosen_config_.reset();
  }
}

std::vector<FlowDesignRow> DigitalFlowDesignsModel::rows() const {
  std::vector<FlowDesignRow> out;
  for (const FlowDesign& d : designs_) out.push_back(FlowDesignRow{d.name, config_text(d), status_text(d), selected_ == d.name});
  return out;
}

void DigitalFlowDesignsModel::select(const std::string& name) {
  if (selected_ != name) chosen_config_.reset();
  selected_ = name;
}

const FlowDesign* DigitalFlowDesignsModel::selected() const {
  if (!selected_) return nullptr;
  const auto it = std::find_if(designs_.begin(), designs_.end(), [this](const FlowDesign& d) { return d.name == *selected_; });
  return it == designs_.end() ? nullptr : &*it;
}

std::vector<std::string> DigitalFlowDesignsModel::config_choices() const {
  const FlowDesign* d = selected();
  return d != nullptr && d->config_files.size() > 1 ? d->config_files : std::vector<std::string>{};
}

bool DigitalFlowDesignsModel::choose_config(const std::string& file) {
  const std::vector<std::string> choices = config_choices();
  if (std::find(choices.begin(), choices.end(), file) == choices.end()) return false;
  chosen_config_ = file;
  return true;
}

std::optional<std::string> DigitalFlowDesignsModel::config_to_open() const {
  const FlowDesign* d = selected();
  if (d == nullptr || d->config_files.empty()) return std::nullopt;
  if (d->config_files.size() == 1) return d->config_files.front();
  return chosen_config_;
}

std::string DigitalFlowDesignsModel::new_design_error(const NewDesignRequest& r) {
  if (r.name.empty() || r.name.find('/') != std::string::npos) return "Enter a design name without '/'.";
  if (r.verilog_file.empty()) return "Enter the Verilog file, relative to the design folder.";
  if (r.clock_port.empty()) return "Enter the clock port.";
  if (!is_decimal_text(r.clock_period, false)) return "The clock period is a number of nanoseconds.";
  return {};
}

ServiceResult DigitalFlowDesignsModel::create(const NewDesignRequest& request) {
  if (const std::string error = new_design_error(request); !error.empty()) {
    return ServiceResult{false, {Finding{{}, Severity::error, error}}};
  }
  ServiceResult r = service_.new_design(request);
  if (!r.ok) return r;
  refresh();
  select(request.name);
  return r;
}

// --- value checks ------------------------------------------------------------------------------

bool is_preprocessor_expression(const std::string& text) {
  std::string_view t = text;
  if (t.size() >= 2 && (t.front() == '"' || t.front() == '\'') && t.back() == t.front()) t = t.substr(1, t.size() - 2);
  constexpr std::array<std::string_view, 5> kPrefixes{"dir::", "pdk_dir::", "ref::", "refg::", "expr::"};
  return std::any_of(kPrefixes.begin(), kPrefixes.end(), [t](std::string_view p) { return t.substr(0, p.size()) == p; });
}

std::optional<Finding> check_value(const std::string& key, const CatalogueEntry* entry, const std::string& text) {
  if (entry == nullptr || entry->type == KeyType::unknown || is_preprocessor_expression(text)) return std::nullopt;
  if (fits(*entry, text)) return std::nullopt;
  const std::string type = entry->type_text.empty() ? std::string{} : " (" + entry->type_text + ")";
  return Finding{"DIGITAL-CONFIG-003", Severity::error,
                 key + " expects " + expected(*entry) + type + "; \"" + text + "\" is not one."};
}

// --- configuration editor ----------------------------------------------------------------------

bool DigitalFlowConfigModel::open(const std::string& design_dir, const std::string& config_file) {
  findings_.clear();
  staged_.clear();
  problems_.clear();
  selected_.reset();
  catalogue_.clear();
  design_dir_ = design_dir;
  doc_ = service_.open_config(design_dir, config_file, findings_);
  if (!doc_) return false;
  if (doc_->tested_version) {
    for (CatalogueEntry& e : service_.catalogue(doc_->librelane_version)) catalogue_.emplace(e.key, std::move(e));
  }
  return true;
}

std::string DigitalFlowConfigModel::title() const {
  if (!doc_) return "Configuration";
  return file_name(design_dir_) + " · " + file_name(doc_->path);
}

bool DigitalFlowConfigModel::read_only() const { return doc_ && doc_->read_only.has_value(); }

std::string DigitalFlowConfigModel::banner() const {
  if (!read_only()) return {};
  return finding_line(*doc_->read_only) + " The configuration opens read-only; it can still be launched.";
}

std::string DigitalFlowConfigModel::catalogue_note() const {
  if (!doc_) return {};
  if (doc_->librelane_version.empty()) return "No installation selected: no types or documentation.";
  if (!doc_->tested_version) {
    return "LibreLane " + doc_->librelane_version + " is not a tested version: no types, and unknown keys are not flagged.";
  }
  return "Types and documentation from LibreLane " + doc_->librelane_version + ".";
}

void DigitalFlowConfigModel::set_filter(std::string text) { filter_ = lower(std::move(text)); }

void DigitalFlowConfigModel::set_show_catalogue(bool show) { show_catalogue_ = show; }

const CatalogueEntry* DigitalFlowConfigModel::entry(const std::string& key) const {
  const auto it = catalogue_.find(key);
  return it == catalogue_.end() ? nullptr : &it->second;
}

std::optional<std::string> DigitalFlowConfigModel::value_of(const std::string& key) const {
  for (auto it = staged_.rbegin(); it != staged_.rend(); ++it) {
    if (it->first == key) return it->second;
  }
  if (!doc_) return std::nullopt;
  for (const ConfigEntry& e : doc_->entries) {
    if (e.key == key) return e.value_text;
  }
  return std::nullopt;
}

bool DigitalFlowConfigModel::matches(const std::string& key) const {
  return filter_.empty() || lower(key).find(filter_) != std::string::npos;
}

ConfigRow DigitalFlowConfigModel::row_for(const std::string& key, bool in_document) const {
  ConfigRow row;
  row.key = key;
  row.value = value_of(key).value_or("");
  row.in_document = in_document;
  row.selected = selected_ == key;
  row.edited = std::any_of(staged_.begin(), staged_.end(), [&key](const auto& s) { return s.first == key; });
  if (const CatalogueEntry* e = entry(key)) {
    row.type = e->type_text;
    row.default_value = e->default_text;
    row.documentation = first_line(e->documentation);
  } else if (doc_ && doc_->tested_version) {
    row.mark = "▲ unknown key";  // a warning, never an error
  }
  if (const auto problem = problems_.find(key); problem != problems_.end()) row.mark = "■ " + problem->second.message;
  return row;
}

std::vector<ConfigRow> DigitalFlowConfigModel::rows() const {
  std::vector<ConfigRow> out;
  if (!doc_) return out;
  for (const ConfigEntry& e : doc_->entries) {
    if (matches(e.key)) out.push_back(row_for(e.key, true));
  }
  for (const auto& [key, value] : staged_) append_new(out, key);  // keys added by an edit, at the end
  if (!show_catalogue_) return out;
  for (const auto& [key, e] : catalogue_) append_new(out, key);
  return out;
}

void DigitalFlowConfigModel::append_new(std::vector<ConfigRow>& rows, const std::string& key) const {
  if (!has_row(rows, key) && matches(key)) rows.push_back(row_for(key, false));
}

void DigitalFlowConfigModel::select(const std::string& key) { selected_ = key; }

std::optional<ConfigKeyDetail> DigitalFlowConfigModel::detail() const {
  if (!selected_) return std::nullopt;
  ConfigKeyDetail d{*selected_, {}, {}, {}, {}};
  if (const CatalogueEntry* e = entry(*selected_)) {
    d.type = e->type_text;
    d.default_value = e->default_text;
    d.documentation = e->documentation;
    d.choices = e->choices;
  }
  return d;
}

std::optional<Finding> DigitalFlowConfigModel::edit(const std::string& key, const std::string& text) {
  if (!doc_) return Finding{{}, Severity::error, "No configuration is open."};
  if (read_only()) return *doc_->read_only;
  staged_.emplace_back(key, text);
  auto problem = check_value(key, entry(key), text);
  if (problem) {
    problems_[key] = *problem;
  } else {
    problems_.erase(key);
  }
  return problem;
}

void DigitalFlowConfigModel::revert() {
  staged_.clear();
  problems_.clear();
}

bool DigitalFlowConfigModel::can_save() const { return doc_ && !read_only() && dirty() && problems_.empty(); }

ServiceResult DigitalFlowConfigModel::refusal() const {
  ServiceResult refused{false, {}};
  for (const auto& [key, f] : problems_) refused.findings.push_back(f);
  if (read_only()) refused.findings.push_back(*doc_->read_only);
  return refused;
}

void DigitalFlowConfigModel::commit_staged() {
  for (const auto& [key, value] : staged_) {
    auto it = std::find_if(doc_->entries.begin(), doc_->entries.end(), [&](const ConfigEntry& e) { return e.key == key; });
    if (it != doc_->entries.end()) {
      it->value_text = value;
    } else {
      doc_->entries.push_back(ConfigEntry{key, value});
    }
  }
  staged_.clear();
}

ServiceResult DigitalFlowConfigModel::save() {
  if (!can_save()) return refusal();
  ServiceResult out;
  for (const auto& [key, value] : staged_) {
    ServiceResult r = service_.set_value(key, value);
    out.findings.insert(out.findings.end(), r.findings.begin(), r.findings.end());
    if (!r.ok) return ServiceResult{false, out.findings};
  }
  ServiceResult saved = service_.save();
  out.findings.insert(out.findings.end(), saved.findings.begin(), saved.findings.end());
  out.ok = saved.ok;
  if (saved.ok) commit_staged();  // the document now holds them
  return out;
}

}  // namespace hefesto::shell::digital
