// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// A small JSON Schema checker for the ops schemas (assets/ops/schemas/):
// the keywords they use only (type object/array/string/integer, required,
// properties, additionalProperties false, items, enum, pattern, maxItems).
// Test-only.
//
// Owner: SCAFFOLD.

#pragma once

#include <algorithm>
#include <regex>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace hefesto::ops::test {

namespace schema_detail {

inline bool has_type(const nlohmann::json& value, const std::string& type) {
  if (type == "object") {
    return value.is_object();
  }
  if (type == "array") {
    return value.is_array();
  }
  if (type == "string") {
    return value.is_string();
  }
  if (type == "integer") {
    return value.is_number_integer();
  }
  return false;
}

inline void check(const nlohmann::json& value, const nlohmann::json& schema, const std::string& at,
                  std::vector<std::string>& errors);

inline void check_object(const nlohmann::json& value, const nlohmann::json& schema, const std::string& at,
                         std::vector<std::string>& errors) {
  for (const auto& name : schema.value("required", nlohmann::json::array())) {
    if (!value.contains(name.get<std::string>())) {
      errors.push_back(at + ": missing " + name.get<std::string>());
    }
  }
  const auto properties = schema.value("properties", nlohmann::json::object());
  for (const auto& [key, member] : value.items()) {
    if (properties.contains(key)) {
      check(member, properties[key], at + "." + key, errors);
    } else if (!schema.value("additionalProperties", true)) {
      errors.push_back(at + ": unexpected " + key);
    }
  }
}

inline void check(const nlohmann::json& value, const nlohmann::json& schema, const std::string& at,
                  std::vector<std::string>& errors) {
  if (schema.contains("type") && !has_type(value, schema["type"].get<std::string>())) {
    errors.push_back(at + ": not " + schema["type"].get<std::string>());
    return;
  }
  if (schema.contains("enum") &&
      std::find(schema["enum"].begin(), schema["enum"].end(), value) == schema["enum"].end()) {
    errors.push_back(at + ": not in enum");
  }
  if (schema.contains("pattern") && value.is_string() &&
      !std::regex_search(value.get<std::string>(), std::regex{schema["pattern"].get<std::string>()})) {
    errors.push_back(at + ": does not match " + schema["pattern"].get<std::string>());
  }
  if (value.is_object()) {
    check_object(value, schema, at, errors);
  }
  if (value.is_array()) {
    if (schema.contains("maxItems") && value.size() > schema["maxItems"].get<std::size_t>()) {
      errors.push_back(at + ": too many items");
    }
    for (std::size_t i = 0; schema.contains("items") && i < value.size(); ++i) {
      check(value[i], schema["items"], at + "[" + std::to_string(i) + "]", errors);
    }
  }
}

}  // namespace schema_detail

/// The violations of `value` against `schema` (empty when it conforms).
inline std::vector<std::string> schema_errors(const nlohmann::json& value, const nlohmann::json& schema) {
  std::vector<std::string> errors;
  schema_detail::check(value, schema, "$", errors);
  return errors;
}

}  // namespace hefesto::ops::test
