// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `template.json` parsing and the path rules (Q-TAPEOUT-148); see
// hefesto/ops/templates/template.hpp.
//
// Owner: PROJECT.

#include "hefesto/ops/templates/template.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/ops/templates/codes.hpp"

namespace hefesto::ops::templates {

namespace {

using json = nlohmann::json;

constexpr std::array<std::pair<Kind, std::string_view>, 4> kKinds = {{
    {Kind::empty_layout, "empty-layout"},
    {Kind::analog_block, "analog-block"},
    {Kind::std_cell, "std-cell"},
    {Kind::shuttle, "shuttle"},
}};

constexpr std::size_t kMaxIdBytes = 64;

std::string prefix(std::string_view where) {
  return "template " + std::string{where} + ": ";
}

/// Forwards SAX events to nlohmann's DOM builder and stops the parse as
/// soon as the nesting exceeds the limit, so a deep document is never
/// built (Q-TAPEOUT-148: "SAX depth").
class DepthLimitedHandler {
 public:
  DepthLimitedHandler(json& root, std::size_t max_depth) : dom_(root, false), max_depth_(max_depth) {}

  // NOLINTBEGIN(readability-identifier-naming): nlohmann's SAX interface names
  bool null() { return dom_.null(); }
  bool boolean(bool value) { return dom_.boolean(value); }
  bool number_integer(json::number_integer_t value) { return dom_.number_integer(value); }
  bool number_unsigned(json::number_unsigned_t value) { return dom_.number_unsigned(value); }
  bool number_float(json::number_float_t value, const json::string_t& text) { return dom_.number_float(value, text); }
  bool string(json::string_t& value) { return dom_.string(value); }
  bool binary(json::binary_t& value) { return dom_.binary(value); }
  bool start_object(std::size_t size) { return open() && dom_.start_object(size); }
  bool key(json::string_t& name) { return dom_.key(name); }
  bool end_object() {
    --depth_;
    return dom_.end_object();
  }
  bool start_array(std::size_t size) { return open() && dom_.start_array(size); }
  bool end_array() {
    --depth_;
    return dom_.end_array();
  }
  bool parse_error(std::size_t position, const std::string& /*token*/, const nlohmann::detail::exception& /*e*/) {
    syntax_position_ = position;
    return false;
  }
  // NOLINTEND(readability-identifier-naming)

  [[nodiscard]] bool too_deep() const noexcept { return too_deep_; }
  [[nodiscard]] std::optional<std::size_t> syntax_position() const noexcept { return syntax_position_; }

 private:
  bool open() {
    if (++depth_ > max_depth_) {
      too_deep_ = true;
      return false;
    }
    return true;
  }

  nlohmann::detail::json_sax_dom_parser<json> dom_;
  std::size_t max_depth_;
  std::size_t depth_ = 0;
  bool too_deep_ = false;
  std::optional<std::size_t> syntax_position_;
};

diag::Outcome<json> parse_bounded(std::string_view text, const TemplateLimits& limits, std::string_view where) {
  if (text.size() > limits.max_manifest_bytes) {
    return diag::make(codes::kManifestSize, prefix(where) + "template.json is " + std::to_string(text.size()) +
                                                " bytes, over the limit of " +
                                                std::to_string(limits.max_manifest_bytes) + " bytes");
  }
  json root;
  DepthLimitedHandler handler(root, limits.max_depth);
  const bool ok = json::sax_parse(text, &handler, json::input_format_t::json, true, false);
  if (handler.too_deep()) {
    return diag::make(codes::kDepth, prefix(where) + "template.json nests deeper than the limit of " +
                                         std::to_string(limits.max_depth));
  }
  if (!ok) {
    return diag::make(codes::kMalformed, prefix(where) + "template.json is not valid JSON (byte " +
                                             std::to_string(handler.syntax_position().value_or(0)) + ")");
  }
  return root;
}

diag::Diagnostic malformed(std::string_view where, std::string text) {
  return diag::make(codes::kMalformed, prefix(where) + std::move(text));
}

/// A required string member; nullopt (and `error` set) when missing or not a string.
std::optional<std::string> string_member(const json& doc, const char* key, std::string_view where,
                                         std::optional<diag::Diagnostic>& error) {
  const auto it = doc.find(key);
  if (it == doc.end() || !it->is_string()) {
    error = malformed(where, std::string{"member \""} + key + "\" must be a string");
    return std::nullopt;
  }
  return it->get<std::string>();
}

std::string optional_string(const json& doc, const char* key) {
  const auto it = doc.find(key);
  return it != doc.end() && it->is_string() ? it->get<std::string>() : std::string{};
}

bool valid_id(std::string_view id) {
  const auto ok_char = [](char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' ||
           c == '-';
  };
  return !id.empty() && id.size() <= kMaxIdBytes && id.front() != '.' && id.front() != '-' &&
         std::all_of(id.begin(), id.end(), ok_char);
}

std::optional<diag::Diagnostic> read_pdk(const json& doc, std::string_view where, Template& out) {
  const auto it = doc.find("pdk");
  if (it == doc.end() || !it->is_object()) {
    return malformed(where, "member \"pdk\" must be an object");
  }
  std::optional<diag::Diagnostic> error;
  if (auto family = string_member(*it, "family", where, error)) {
    out.pdk_family = std::move(*family);
  } else {
    return error;
  }
  const auto variants = it->find("variants");
  if (variants == it->end() || !variants->is_array() || variants->empty()) {
    return malformed(where, "member \"pdk.variants\" must be a non-empty array of strings");
  }
  for (const auto& variant : *variants) {
    if (!variant.is_string() || variant.get<std::string>().empty()) {
      return malformed(where, "member \"pdk.variants\" must be a non-empty array of strings");
    }
    out.pdk_variants.push_back(variant.get<std::string>());
  }
  return std::nullopt;
}

std::optional<diag::Diagnostic> read_settings(const json& doc, std::string_view where, Template& out) {
  const auto it = doc.find("settings");
  if (it == doc.end()) {
    return std::nullopt;
  }
  if (!it->is_object()) {
    return malformed(where, "member \"settings\" must be an object");
  }
  for (const auto& [name, value] : it->items()) {
    if (value.is_string()) {
      out.settings.emplace_back(name, value.get<std::string>());
    } else if (value.is_boolean()) {
      out.settings.emplace_back(name, value.get<bool>() ? "on" : "off");
    } else {
      return malformed(where, "setting \"" + name + "\" must be a string or a boolean");
    }
  }
  std::sort(out.settings.begin(), out.settings.end());
  return std::nullopt;
}

std::optional<diag::Diagnostic> read_file_entry(const json& entry, const TemplateLimits& limits,
                                                std::string_view where, Template& out) {
  if (!entry.is_object()) {
    return malformed(where, "every entry of \"files\" must be an object");
  }
  std::optional<diag::Diagnostic> error;
  auto source = string_member(entry, "source", where, error);
  auto dest = source ? string_member(entry, "dest", where, error) : std::nullopt;
  if (!dest) {
    return error;
  }
  const auto substitute = entry.find("substitute");
  if (substitute != entry.end() && !substitute->is_boolean()) {
    return malformed(where, "member \"substitute\" of " + *source + " must be a boolean");
  }
  if (auto ok = check_relative_path(*source, limits, "source", where); !ok) {
    return ok.error();
  }
  if (auto ok = check_relative_path(*dest, limits, "destination", where); !ok) {
    return ok.error();
  }
  out.files.push_back(TemplateFile{std::move(*source), std::move(*dest),
                                   substitute != entry.end() && substitute->get<bool>()});
  return std::nullopt;
}

/// Destinations are unique, and `hefesto.project` is written by the
/// project writer (app/project_file), never by a template.
std::optional<diag::Diagnostic> check_destinations(const Template& tpl, std::string_view where) {
  std::set<std::string_view> seen;
  for (const auto& file : tpl.files) {
    if (file.dest == "hefesto.project") {
      return diag::make(codes::kDestination,
                        prefix(where) + "destination hefesto.project is reserved for the project file");
    }
    if (!seen.insert(file.dest).second) {
      return diag::make(codes::kDestination, prefix(where) + "two files have the destination " + file.dest);
    }
  }
  return std::nullopt;
}

std::optional<diag::Diagnostic> read_files(const json& doc, const TemplateLimits& limits, std::string_view where,
                                           Template& out) {
  const auto it = doc.find("files");
  if (it == doc.end() || !it->is_array()) {
    return malformed(where, "member \"files\" must be an array");
  }
  if (it->size() > limits.max_files) {
    return diag::make(codes::kFileCount, prefix(where) + "lists " + std::to_string(it->size()) +
                                             " files, over the limit of " + std::to_string(limits.max_files));
  }
  for (const auto& entry : *it) {
    if (auto error = read_file_entry(entry, limits, where, out)) {
      return error;
    }
  }
  return check_destinations(out, where);
}

std::optional<diag::Diagnostic> read_identity(const json& doc, std::string_view where, Template& out) {
  std::optional<diag::Diagnostic> error;
  const auto format = string_member(doc, "format", where, error);
  if (!format) {
    return error;
  }
  if (*format != kFormat) {
    return malformed(where, "format \"" + *format + "\" is not " + std::string{kFormat});
  }
  auto id = string_member(doc, "id", where, error);
  auto kind = id ? string_member(doc, "kind", where, error) : std::nullopt;
  auto top = kind ? string_member(doc, "top_cell", where, error) : std::nullopt;
  if (!top) {
    return error;
  }
  if (!valid_id(*id)) {
    return malformed(where, "id \"" + *id + "\" is not a valid template id");
  }
  const auto parsed_kind = parse_kind(*kind);
  if (!parsed_kind) {
    return malformed(where, "kind \"" + *kind + "\" is not one of empty-layout, analog-block, std-cell, shuttle");
  }
  out.id = std::move(*id);
  out.kind = *parsed_kind;
  out.top_cell = std::move(*top);
  out.title = optional_string(doc, "title");
  out.description = optional_string(doc, "description");
  out.shuttle_program = optional_string(doc, "shuttle_program");
  return std::nullopt;
}

bool bad_character(char c) {
  return c == '\\' || c == '\0';
}

}  // namespace

std::string_view kind_name(Kind kind) noexcept {
  for (const auto& [value, name] : kKinds) {
    if (value == kind) {
      return name;
    }
  }
  return "empty-layout";
}

std::optional<Kind> parse_kind(std::string_view name) noexcept {
  for (const auto& [value, text] : kKinds) {
    if (text == name) {
      return value;
    }
  }
  return std::nullopt;
}

bool Template::serves(std::string_view variant) const noexcept {
  return std::find(pdk_variants.begin(), pdk_variants.end(), variant) != pdk_variants.end();
}

diag::Status check_relative_path(std::string_view path, const TemplateLimits& limits, std::string_view what,
                                 std::string_view where) {
  const auto refuse = [&](std::string_view rule) -> diag::Status {
    return diag::make(codes::kPath, prefix(where) + std::string{what} + " path \"" + std::string{path} + "\" " +
                                        std::string{rule});
  };
  if (path.empty()) {
    return refuse("is empty");
  }
  if (path.size() > limits.max_path_bytes) {
    return refuse("is longer than " + std::to_string(limits.max_path_bytes) + " bytes");
  }
  if (path.front() == '/') {
    return refuse("is absolute");
  }
  if (std::any_of(path.begin(), path.end(), bad_character)) {
    return refuse("holds a backslash or NUL");
  }
  std::size_t start = 0;
  while (start <= path.size()) {
    const std::size_t end = std::min(path.find('/', start), path.size());
    const std::string_view segment = path.substr(start, end - start);
    if (segment.empty()) {
      return refuse("has an empty segment");
    }
    if (segment == "..") {
      return refuse("contains ..");
    }
    if (segment == ".") {
      return refuse("has a . segment");
    }
    if (segment.size() > limits.max_segment_bytes) {
      return refuse("has a segment longer than " + std::to_string(limits.max_segment_bytes) + " bytes");
    }
    start = end + 1;
  }
  return diag::Done{};
}

diag::Outcome<Template> parse_template(std::string_view text, const TemplateLimits& limits, std::string_view where) {
  auto doc = parse_bounded(text, limits, where);
  if (!doc) {
    return doc.error();
  }
  if (!doc.value().is_object()) {
    return malformed(where, "template.json must hold an object");
  }
  Template out;
  for (const auto reader : {read_identity, read_pdk, read_settings}) {
    if (auto error = reader(doc.value(), where, out)) {
      return *error;
    }
  }
  if (auto error = read_files(doc.value(), limits, where, out)) {
    return *error;
  }
  return out;
}

}  // namespace hefesto::ops::templates
