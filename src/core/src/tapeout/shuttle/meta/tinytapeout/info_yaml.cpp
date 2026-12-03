// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// tt::InfoYaml (the typed view of info.yaml) and tt::validate, which
// reports what tt-support-tools @ 9d13ff3e reports for the same file:
// project_info.py ProjectInfo/PinoutSection (yaml_version, project keys,
// tiles, analog_pins, VAPWR, language and top_module, clock_hz, pinout) and
// precheck.py (GDS stem equals top_module). Values are read with YAML 1.1
// resolution as PyYAML's safe_load does, and Python's truthiness and
// "is an int" (bool included) rules are kept.
//
// Owner: META (openspec/changes/m13-tapeout-shuttle/design.md D6).

#include "hefesto/tapeout/shuttle/meta/tinytapeout/info_yaml.hpp"

#include <algorithm>
#include <string>
#include <utility>

namespace hefesto::tapeout::shuttle::tt {

namespace {

using yaml::Node;
using yaml::NodeKind;

/// Python's `isinstance(v, int)`: integers and booleans.
std::optional<std::int64_t> int_like(const Node* node) noexcept {
  if (node == nullptr) {
    return std::nullopt;
  }
  if (const auto b = node->as_bool()) {
    return *b ? 1 : 0;
  }
  return node->as_int();
}

/// Python's truthiness of a loaded value.
bool truthy(const Node* node) noexcept {
  if (node == nullptr || node->is_null()) {
    return false;
  }
  if (node->kind != NodeKind::scalar) {
    return !node->children.empty();
  }
  if (const auto value = int_like(node)) {
    return *value != 0;
  }
  return !node->value.empty();
}

/// `dict.get(key)` is None: absent or a null value.
bool none(const Node* node) noexcept {
  return node == nullptr || node->is_null();
}

bool empty_string(const Node* node) noexcept {
  return node != nullptr && node->is_string() && node->value.empty();
}

/// Python's str() of a scalar value as an f-string prints it.
std::string py_str(const Node& node) {
  if (const auto b = node.as_bool()) {
    return *b ? "True" : "False";
  }
  if (const auto i = node.as_int()) {
    return std::to_string(*i);
  }
  return node.is_null() ? "None" : node.value;
}

/// Python's repr() of a str.
std::string py_repr(std::string_view text) {
  const bool double_quote = text.find('\'') != std::string_view::npos && text.find('"') == std::string_view::npos;
  const char quote = double_quote ? '"' : '\'';
  std::string out(1, quote);
  for (const char c : text) {
    if (c == '\\' || c == quote) {
      out.push_back('\\');
    }
    out.push_back(c);
  }
  out.push_back(quote);
  return out;
}

std::string scalar_text(const Node* node) {
  return node != nullptr && node->kind == NodeKind::scalar ? node->value : std::string{};
}

/// `len()` of a loaded value (None counts 0).
std::size_t py_len(const Node* node) noexcept {
  if (node == nullptr || node->is_null()) {
    return 0;
  }
  return node->kind == NodeKind::scalar ? node->value.size() : node->children.size();
}

class Checker {
 public:
  Checker(const InfoYaml& info, const ProgramProfile& profile) : info_(info), profile_(profile) {}

  std::vector<diag::Diagnostic> run(const ValidateOptions& options) {
    check_version();
    project_ = info_.document.root().find("project");
    if (none(project_) || project_->kind != NodeKind::mapping) {
      add("TAPEOUT-SHUTTLE-230", "Missing 'project' section", project_);
      return std::move(errors_);
    }
    check_text("title", "Project title cannot be empty");
    check_text("author", "Project author cannot be empty");
    check_text("description", "Project description cannot be empty");
    check_tiles();
    check_analog();
    check_language();
    check_clock();
    check_pinout();
    check_gds(options.gds_file);
    return std::move(errors_);
  }

 private:
  const InfoYaml& info_;
  const ProgramProfile& profile_;
  const Node* project_ = nullptr;
  std::int64_t analog_pins_ = 0;
  std::vector<diag::Diagnostic> errors_;

  void add(std::string_view code, std::string text, const Node* at) {
    const auto line = static_cast<std::uint32_t>(at != nullptr ? at->line : 0);
    errors_.push_back(diag::make(code, std::move(text), diag::SourceLocation{"", line}));
  }

  [[nodiscard]] const Node* field(std::string_view key) const noexcept { return project_->find(key); }

  void missing(std::string_view code, std::string_view key) {
    add(code, "Missing key '" + std::string{key} + "' in 'project' section", project_);
  }

  void check_version() {
    const Node* version = info_.document.root().find("yaml_version");
    if (none(version)) {
      add("TAPEOUT-SHUTTLE-234", "Missing 'yaml_version'", version);
    } else if (int_like(version) != kYamlVersion) {
      add("TAPEOUT-SHUTTLE-234",
          "Unsupported YAML version: " + py_str(*version) + ", expected " + std::to_string(kYamlVersion), version);
    }
  }

  void check_text(std::string_view key, std::string_view empty_text) {
    const Node* node = field(key);
    if (none(node)) {
      missing("TAPEOUT-SHUTTLE-230", key);
    } else if (empty_string(node)) {
      add("TAPEOUT-SHUTTLE-230", std::string{empty_text}, node);
    }
  }

  void check_tiles() {
    if (profile_.slots.empty()) {
      return;
    }
    const Node* tiles = field("tiles");
    if (none(tiles)) {
      missing("TAPEOUT-SHUTTLE-236", "tiles");
      return;
    }
    const bool known = tiles->is_string() && std::any_of(profile_.slots.begin(), profile_.slots.end(),
                                                         [&](const auto& slot) { return slot.name == tiles->value; });
    if (!known) {
      add("TAPEOUT-SHUTTLE-236", "Invalid value for 'tiles' in 'project' section: " + py_str(*tiles), tiles);
    }
  }

  void check_analog() {
    const Node* node = field("analog_pins");
    const std::optional<std::int64_t> pins = node == nullptr ? std::optional<std::int64_t>{0} : int_like(node);
    if (!pins) {
      add("TAPEOUT-SHUTTLE-230", "Invalid value for 'analog_pins' in 'project' section, must be an integer", node);
    } else if (*pins < 0 || *pins > kAnalogPins) {
      add("TAPEOUT-SHUTTLE-230",
          "Invalid value for 'analog_pins' in 'project' section, must be between 0 and " +
              std::to_string(kAnalogPins),
          node);
    } else {
      analog_pins_ = *pins;
    }
    if (info_.uses_vapwr && analog_pins_ == 0) {
      const Node* vapwr = field("uses_vapwr") != nullptr ? field("uses_vapwr") : field("uses_3v3");
      add("TAPEOUT-SHUTTLE-232", "Projects with VAPWR power need at least one analog pin", vapwr);
    }
  }

  void check_language() {
    const Node* language = field("language");
    if (none(language)) {
      missing("TAPEOUT-SHUTTLE-230", "language");
      return;
    }
    if (empty_string(language)) {
      add("TAPEOUT-SHUTTLE-230", "Project language cannot be empty", language);
      return;
    }
    if (language->is_string() && language->value == "Wokwi") {
      check_wokwi();
      return;
    }
    check_top_module();
    check_sources();
  }

  void check_wokwi() {
    const Node* id = field("wokwi_id");
    if (none(id)) {
      missing("TAPEOUT-SHUTTLE-230", "wokwi_id");
    } else if (id->is_string() && (id->value.empty() || id->value == "0")) {
      add("TAPEOUT-SHUTTLE-230", "Please provide a valid Wokwi project ID", id);
    }
  }

  void check_top_module() {
    const Node* top = field("top_module");
    if (none(top)) {
      missing("TAPEOUT-SHUTTLE-231", "top_module");
    } else if (!top->is_string() || !top->value.starts_with("tt_um_")) {
      add("TAPEOUT-SHUTTLE-231", "Top module must start with 'tt_um_' (e.g. tt_um_my_project)", top);
    }
  }

  void check_sources() {
    const Node* sources = field("source_files");
    if (sources == nullptr) {
      missing("TAPEOUT-SHUTTLE-230", "source_files");
    } else if (py_len(sources) == 0) {
      add("TAPEOUT-SHUTTLE-230", "No source files specified", sources);
    }
  }

  void check_clock() {
    const Node* clock = field("clock_hz");
    if (clock == nullptr) {
      missing("TAPEOUT-SHUTTLE-230", "clock_hz");
    } else if (!int_like(clock)) {
      add("TAPEOUT-SHUTTLE-230", "Invalid value for 'clock_hz' in 'project' section, must be an integer", clock);
    }
  }

  void check_pinout() {
    const Node* pinout = info_.document.root().find("pinout");
    if (pinout == nullptr) {
      add("TAPEOUT-SHUTTLE-233", "Missing 'pinout' section", nullptr);
      return;
    }
    std::vector<std::string> remaining = pinout->kind == NodeKind::mapping ? pinout->keys : std::vector<std::string>{};
    check_pins(*pinout, "ui", kDigitalPins, false, remaining);
    check_pins(*pinout, "uo", kDigitalPins, false, remaining);
    check_pins(*pinout, "uio", kDigitalPins, false, remaining);
    check_pins(*pinout, "ua", kAnalogPins, analog_pins_ == 0, remaining);
    if (!remaining.empty()) {
      std::string list;
      for (const auto& key : remaining) {
        list += (list.empty() ? "" : ", ") + py_repr(key);
      }
      add("TAPEOUT-SHUTTLE-233", "Invalid keys [" + list + "] in 'pinout' section. Please remove them.", pinout);
    }
  }

  /// PinoutSection._pins: `ua` is optional (absent `ua[0]` ends it) unless
  /// the project has analog pins (Hefesto's rule, spec "Tiny Tapeout
  /// metadata"). A found pin is removed from `remaining`.
  void check_pins(const Node& pinout, std::string_view name, std::int64_t count, bool optional,
                  std::vector<std::string>& remaining) {
    for (std::int64_t i = 0; i < count; ++i) {
      const std::string key = std::string{name} + "[" + std::to_string(i) + "]";
      const Node* pin = pinout.find(key);
      if (none(pin)) {
        if (optional && i == 0) {
          return;
        }
        add("TAPEOUT-SHUTTLE-233", "Missing '" + key + "' in 'pinout' section", &pinout);
        continue;
      }
      std::erase(remaining, key);
    }
  }

  void check_gds(std::string_view gds_file) {
    if (gds_file.empty()) {
      return;
    }
    std::string_view stem = gds_file.substr(gds_file.find_last_of('/') + 1);
    for (const std::string_view suffix : {".gds.gz", ".gds", ".oas"}) {
      if (stem.ends_with(suffix)) {
        stem.remove_suffix(suffix.size());
        break;
      }
    }
    const std::string top = precheck_top();
    if (stem != top) {
      add("TAPEOUT-SHUTTLE-235", "The GDS file stem '" + std::string{stem} + "' must equal top_module '" + top + "'",
          field("top_module"));
    }
  }

  /// The top precheck.py compares the GDS stem with (precheck.py:450-452):
  /// `top_module` when the key is present, even for Wokwi, otherwise
  /// `tt_um_wokwi_<wokwi_id>` (Q-TAPEOUT-108).
  [[nodiscard]] std::string precheck_top() const {
    if (const Node* top = field("top_module"); top != nullptr) {
      return py_str(*top);
    }
    const Node* id = field("wokwi_id");
    return "tt_um_wokwi_" + (id != nullptr ? py_str(*id) : std::string{"0"});
  }
};

std::int64_t analog_pins_of(const Node* project) noexcept {
  const Node* node = project != nullptr ? project->find("analog_pins") : nullptr;
  const auto pins = node == nullptr ? std::optional<std::int64_t>{0} : int_like(node);
  return pins && *pins >= 0 && *pins <= kAnalogPins ? *pins : 0;
}

bool uses_vapwr_of(const Node* project) noexcept {
  if (project == nullptr) {
    return false;
  }
  const Node* vapwr = project->find("uses_vapwr");
  return truthy(vapwr != nullptr ? vapwr : project->find("uses_3v3"));
}

std::string top_module_of(const Node* project) {
  if (project == nullptr) {
    return {};
  }
  if (scalar_text(project->find("language")) == "Wokwi") {
    const Node* id = project->find("wokwi_id");
    return id != nullptr && !id->is_null() ? "tt_um_wokwi_" + py_str(*id) : std::string{};
  }
  return scalar_text(project->find("top_module"));
}

}  // namespace

InfoYaml InfoYaml::from(const yaml::Document& document) {
  InfoYaml info;
  info.document = document;
  const Node* project = document.root().find("project");
  if (project != nullptr && project->kind != NodeKind::mapping) {
    project = nullptr;
  }
  info.top_module = top_module_of(project);
  info.tiles = project != nullptr ? scalar_text(project->find("tiles")) : std::string{};
  info.language = project != nullptr ? scalar_text(project->find("language")) : std::string{};
  if (const Node* sources = project != nullptr ? project->find("source_files") : nullptr;
      sources != nullptr && sources->kind == NodeKind::sequence) {
    for (const Node& item : sources->children) {
      info.source_files.push_back(scalar_text(&item));
    }
  }
  info.analog_pins = analog_pins_of(project);
  info.uses_vapwr = uses_vapwr_of(project);
  info.yaml_version = int_like(document.root().find("yaml_version"));
  return info;
}

TtTemplateQuery InfoYaml::template_query() const {
  TtTemplateQuery query;
  query.analog_pins = static_cast<int>(analog_pins);
  query.uses_vapwr = uses_vapwr;
  query.tiles = tiles;
  return query;
}

std::vector<diag::Diagnostic> validate(const InfoYaml& info, const ProgramProfile& profile,
                                       const ValidateOptions& options) {
  return Checker{info, profile}.run(options);
}

}  // namespace hefesto::tapeout::shuttle::tt
