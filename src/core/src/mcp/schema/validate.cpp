// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The JSON Schema subset validator and its schema self-check (design D8).
// No regular-expression engine: `pattern` names one of three fixed patterns
// matched by hand.
//
// Owner: TOOLS root (m11-agent-mcp-server design D3).

#include "hefesto/mcp/schema/validate.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstddef>
#include <optional>
#include <string>

#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/limits.hpp"

namespace hefesto::mcp::schema {

namespace {

constexpr std::array<std::string_view, 16> kKeywords = {
    "type",     "properties", "required", "additionalProperties", "items",     "enum",  "minimum", "maximum",
    "minItems", "maxItems",   "maxLength", "pattern",             "oneOf",     "title", "description", "default"};

diag::Diagnostic mismatch(const std::string& path, std::string text) {
  return diag::make(codes::kSchemaMismatch,
                    "Arguments do not match the tool's input schema at " + (path.empty() ? "/" : path) + ": " +
                        std::move(text));
}

diag::Diagnostic bad_schema(const std::string& path, std::string text) {
  return diag::make(codes::kSchemaMismatch,
                    "Schema outside the supported subset at " + (path.empty() ? "/" : path) + ": " + std::move(text));
}

std::string child(const std::string& path, std::string_view key) {
  std::string escaped;
  for (const char c : key) {
    escaped += c == '~' ? std::string{"~0"} : c == '/' ? std::string{"~1"} : std::string(1, c);
  }
  return path + "/" + escaped;
}

std::string child(const std::string& path, std::size_t index) {
  return path + "/" + std::to_string(index);
}

// --- the fixed patterns ---------------------------------------------------

bool is_digit(char c) noexcept {
  return c >= '0' && c <= '9';
}

bool layer_char(char c) noexcept {
  return std::isalnum(static_cast<unsigned char>(c)) != 0 || std::string_view{"_.$*+-"}.find(c) != std::string_view::npos;
}

bool cell_char(char c) noexcept {
  return std::isspace(static_cast<unsigned char>(c)) == 0 && c != '/' && c != '\\';
}

std::size_t skip_digits(std::string_view t, std::size_t i) noexcept {
  while (i < t.size() && is_digit(t[i])) {
    ++i;
  }
  return i;
}

// The mantissa of kUnitPattern: digits with an optional fraction, or a
// fraction alone; returns the index after it or npos.
std::size_t unit_mantissa(std::string_view t, std::size_t i) noexcept {
  const std::size_t integer_end = skip_digits(t, i);
  const bool has_integer = integer_end > i;
  i = integer_end;
  if (i < t.size() && t[i] == '.') {
    const std::size_t fraction_end = skip_digits(t, i + 1);
    if (!has_integer && fraction_end == i + 1) {
      return std::string_view::npos;
    }
    return fraction_end;
  }
  return has_integer ? i : std::string_view::npos;
}

bool unit_text(std::string_view t) noexcept {
  std::size_t i = t.empty() || (t[0] != '+' && t[0] != '-') ? 0 : 1;
  i = unit_mantissa(t, i);
  if (i == std::string_view::npos) {
    return false;
  }
  if (i < t.size() && (t[i] == 'e' || t[i] == 'E')) {
    std::size_t j = i + 1;
    if (j < t.size() && (t[j] == '+' || t[j] == '-')) {
      ++j;
    }
    const std::size_t end = skip_digits(t, j);
    if (end > j) {
      i = end;
    }
  }
  const std::string_view suffix = t.substr(i);
  return suffix == "i" || suffix == "l" || suffix == "g" || suffix == "um" || suffix == "nm" || suffix == "mm" ||
         suffix == "cm";
}

bool known_pattern(std::string_view pattern) noexcept {
  return pattern == kLayerPattern || pattern == kCellPattern || pattern == kUnitPattern;
}

bool matches(std::string_view pattern, std::string_view text) {
  if (pattern == kUnitPattern) {
    return unit_text(text);
  }
  if (text.empty()) {
    return false;
  }
  if (pattern == kLayerPattern) {
    return std::all_of(text.begin(), text.end(), layer_char);
  }
  return std::all_of(text.begin(), text.end(), cell_char);
}

// --- validation -----------------------------------------------------------

std::size_t code_points(std::string_view text) noexcept {
  return static_cast<std::size_t>(
      std::count_if(text.begin(), text.end(), [](char c) { return (static_cast<unsigned char>(c) & 0xC0U) != 0x80U; }));
}

bool has_type(const Json& value, std::string_view type) {
  if (type == "object") {
    return value.is_object();
  }
  if (type == "array") {
    return value.is_array();
  }
  if (type == "string") {
    return value.is_string();
  }
  if (type == "boolean") {
    return value.is_boolean();
  }
  if (type == "number") {
    return is_number(value);
  }
  return type == "integer" && is_integral_number(value);
}

bool equal_values(const Json& a, const Json& b) {
  if (is_number(a) && is_number(b)) {
    return number_as_double(a) == number_as_double(b);
  }
  return a == b;
}

diag::Status check_value(const Json& schema, const Json& value, const std::string& path);

diag::Status check_number(const Json& schema, const Json& value, const std::string& path) {
  if (!schema.contains("minimum") && !schema.contains("maximum")) {
    return diag::Done{};  // the 40,000 coordinates of a 10,000-rectangle paint: no bound, no parse
  }
  const std::optional<double> v = number_as_double(value);
  if (schema.contains("minimum") && v < number_as_double(schema["minimum"])) {
    return mismatch(path, "below the minimum " + write_json(schema["minimum"]));
  }
  if (schema.contains("maximum") && v > number_as_double(schema["maximum"])) {
    return mismatch(path, "above the maximum " + write_json(schema["maximum"]));
  }
  return diag::Done{};
}

diag::Status check_string(const Json& schema, const Json& value, const std::string& path) {
  const auto& text = value.get_ref<const std::string&>();
  if (schema.contains("maxLength") && code_points(text) > schema["maxLength"].get<std::size_t>()) {
    return mismatch(path, "longer than " + write_json(schema["maxLength"]) + " characters");
  }
  if (schema.contains("pattern") && !matches(schema["pattern"].get<std::string>(), text)) {
    return mismatch(path, "does not match the pattern " + schema["pattern"].get<std::string>());
  }
  return diag::Done{};
}

diag::Status check_array(const Json& schema, const Json& value, const std::string& path) {
  if (schema.contains("maxItems") && value.size() > schema["maxItems"].get<std::size_t>()) {
    return mismatch(path, "more than " + write_json(schema["maxItems"]) + " items");
  }
  if (schema.contains("minItems") && value.size() < schema["minItems"].get<std::size_t>()) {
    return mismatch(path, "fewer than " + write_json(schema["minItems"]) + " items");
  }
  if (!schema.contains("items")) {
    return diag::Done{};
  }
  for (std::size_t i = 0; i < value.size(); ++i) {
    if (diag::Status s = check_value(schema["items"], value[i], child(path, i)); !s.ok()) {
      return s;
    }
  }
  return diag::Done{};
}

diag::Status check_object(const Json& schema, const Json& value, const std::string& path) {
  static const Json kNoProperties = Json::object();
  const Json& properties = schema.contains("properties") ? schema["properties"] : kNoProperties;
  if (schema.contains("required")) {
    for (const Json& name : schema["required"]) {
      if (!value.contains(name.get<std::string>())) {
        return mismatch(path, "the member \"" + name.get<std::string>() + "\" is required");
      }
    }
  }
  for (const auto& [key, member] : value.items()) {
    if (!properties.contains(key)) {
      return mismatch(path, "the member \"" + key + "\" is not allowed");
    }
    if (diag::Status s = check_value(properties[key], member, child(path, key)); !s.ok()) {
      return s;
    }
  }
  return diag::Done{};
}

diag::Status check_one_of(const Json& schema, const Json& value, const std::string& path) {
  std::size_t matched = 0;
  for (const Json& option : schema["oneOf"]) {
    matched += check_value(option, value, path).ok() ? 1U : 0U;
  }
  return matched == 1 ? diag::Status{diag::Done{}}
                      : diag::Status{mismatch(path, matched == 0 ? "matches none of the allowed forms"
                                                                 : "matches more than one allowed form")};
}

diag::Status check_enum(const Json& schema, const Json& value, const std::string& path) {
  for (const Json& allowed : schema["enum"]) {
    if (equal_values(allowed, value)) {
      return diag::Done{};
    }
  }
  return mismatch(path, "not one of " + write_json(schema["enum"]));
}

// The keyword switch (design D8; cognitive complexity up to 25 allowed).
diag::Status check_value(const Json& schema, const Json& value, const std::string& path) {
  if (schema.contains("oneOf")) {
    return check_one_of(schema, value, path);
  }
  if (schema.contains("enum")) {
    if (diag::Status s = check_enum(schema, value, path); !s.ok()) {
      return s;
    }
  }
  if (!schema.contains("type")) {
    return diag::Done{};
  }
  const auto& type = schema["type"].get_ref<const std::string&>();
  if (!has_type(value, type)) {
    return mismatch(path, "expected " + type);
  }
  if (type == "object") {
    return check_object(schema, value, path);
  }
  if (type == "array") {
    return check_array(schema, value, path);
  }
  if (type == "string") {
    return check_string(schema, value, path);
  }
  if (type == "number" || type == "integer") {
    return check_number(schema, value, path);
  }
  return diag::Done{};
}

// --- the schema self-check ------------------------------------------------

diag::Status check_subschema(const Json& schema, const std::string& path);

std::optional<std::size_t> size_bound(const Json& schema, std::string_view keyword) {
  const std::optional<std::int64_t> bound =
      schema.contains(keyword) && schema[keyword].is_number_integer() ? number_as_int64(schema[keyword]) : std::nullopt;
  if (!bound || *bound < 0) {
    return std::nullopt;
  }
  return static_cast<std::size_t>(*bound);
}

diag::Status check_object_schema(const Json& schema, const std::string& path) {
  if (!schema.contains("additionalProperties") || schema["additionalProperties"] != Json(false)) {
    return bad_schema(path, "an object schema needs \"additionalProperties\": false");
  }
  const Json properties = schema.value("properties", Json::object());
  if (!properties.is_object()) {
    return bad_schema(path, "\"properties\" must be an object");
  }
  for (const auto& [key, member] : properties.items()) {
    if (diag::Status s = check_subschema(member, child(child(path, "properties"), key)); !s.ok()) {
      return s;
    }
  }
  const Json required = schema.value("required", Json::array());
  for (const Json& name : required) {
    if (!name.is_string() || !properties.contains(name.get<std::string>())) {
      return bad_schema(path, "\"required\" names a member that is not in \"properties\"");
    }
  }
  return diag::Done{};
}

diag::Status check_array_schema(const Json& schema, const std::string& path) {
  const std::optional<std::size_t> max_items = size_bound(schema, "maxItems");
  if (!max_items || *max_items > JsonLimits{}.max_array) {
    return bad_schema(path, "an array schema needs \"maxItems\" of at most " + std::to_string(JsonLimits{}.max_array));
  }
  if (!schema.contains("items")) {
    return bad_schema(path, "an array schema needs \"items\"");
  }
  return check_subschema(schema["items"], child(path, "items"));
}

diag::Status check_string_schema(const Json& schema, const std::string& path) {
  const std::optional<std::size_t> max_length = size_bound(schema, "maxLength");
  if (!schema.contains("enum") && (!max_length || *max_length > JsonLimits{}.max_string)) {
    return bad_schema(path, "a string schema needs \"maxLength\" of at most " +
                                std::to_string(JsonLimits{}.max_string));
  }
  if (schema.contains("pattern") &&
      (!schema["pattern"].is_string() || !known_pattern(schema["pattern"].get<std::string>()))) {
    return bad_schema(path, "only the fixed layer, cell and unit patterns are supported");
  }
  return diag::Done{};
}

diag::Status check_keywords(const Json& schema, const std::string& path) {
  for (const auto& [key, member] : schema.items()) {
    if (std::find(kKeywords.begin(), kKeywords.end(), key) == kKeywords.end()) {
      return bad_schema(path, "unsupported keyword \"" + key + "\"");
    }
  }
  if (schema.contains("oneOf")) {
    if (!schema["oneOf"].is_array() || schema["oneOf"].empty()) {
      return bad_schema(path, "\"oneOf\" must be a non-empty array");
    }
    for (std::size_t i = 0; i < schema["oneOf"].size(); ++i) {
      if (diag::Status s = check_subschema(schema["oneOf"][i], child(child(path, "oneOf"), i)); !s.ok()) {
        return s;
      }
    }
  }
  if (schema.contains("enum") && (!schema["enum"].is_array() || schema["enum"].empty())) {
    return bad_schema(path, "\"enum\" must be a non-empty array");
  }
  return diag::Done{};
}

diag::Status check_subschema(const Json& schema, const std::string& path) {
  if (!schema.is_object()) {
    return bad_schema(path, "a schema must be an object");
  }
  if (diag::Status s = check_keywords(schema, path); !s.ok()) {
    return s;
  }
  if (!schema.contains("type")) {
    return schema.contains("oneOf") || schema.contains("enum")
               ? diag::Status{diag::Done{}}
               : diag::Status{bad_schema(path, "a schema needs \"type\", \"oneOf\" or \"enum\"")};
  }
  if (!schema["type"].is_string()) {
    return bad_schema(path, "\"type\" must be one type name");
  }
  const auto& type = schema["type"].get_ref<const std::string&>();
  if (type == "object") {
    return check_object_schema(schema, path);
  }
  if (type == "array") {
    return check_array_schema(schema, path);
  }
  if (type == "string") {
    return check_string_schema(schema, path);
  }
  if (type == "number" || type == "integer" || type == "boolean") {
    return diag::Done{};
  }
  return bad_schema(path, "unsupported type \"" + type + "\"");
}

}  // namespace

diag::Status validate(const Json& schema, const Json& value) {
  return check_value(schema, value, "");
}

diag::Status check_schema(const Json& schema) {
  return check_subschema(schema, "");
}

}  // namespace hefesto::mcp::schema
