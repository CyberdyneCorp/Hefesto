// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Type checks of configuration values against the catalogue's type strings
// and the reading of script words as values (catalogue.hpp; Q-DIGITAL-20,
// -59). The catalogue writes LibreLane's Python types: `bool`, `int`,
// `Decimal`, `str`, `Path`, `List[T]`, `Tuple[A, B, ...]`, `Dict[K, V]`,
// `{class}` references to LibreLane classes (dictionaries), literal choices
// `'a'｜'b'`, unions `(A｜B)` and a trailing `?` for an optional value. As
// LibreLane does, a list or tuple variable also takes one string (which
// LibreLane splits), and a number variable a numeric string. A preprocessor
// expression is never checked. An unknown type string accepts anything.
//
// Owner: CONFIG.

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

#include "digital/config/readers.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/config/catalogue.hpp"
#include "hefesto/pcell/framework/tcl_list.hpp"

namespace hefesto::digital::config {

namespace {

constexpr std::string_view kBar = "\xEF\xBD\x9C";  // U+FF5C, the catalogue's union bar

std::string_view trim(std::string_view s) noexcept {
  while (!s.empty() && s.front() == ' ') {
    s.remove_prefix(1);
  }
  while (!s.empty() && s.back() == ' ') {
    s.remove_suffix(1);
  }
  return s;
}

// The parts of `s` separated by `sep` outside brackets, parentheses and
// back-quotes.
std::vector<std::string_view> split_top(std::string_view s, std::string_view sep) {
  std::vector<std::string_view> parts;
  int depth = 0;
  bool quoted = false;
  std::size_t from = 0;
  for (std::size_t i = 0; i < s.size(); ++i) {
    const char c = s[i];
    quoted = c == '`' ? !quoted : quoted;
    depth += !quoted && (c == '[' || c == '(') ? 1 : 0;
    depth -= !quoted && (c == ']' || c == ')') ? 1 : 0;
    if (depth == 0 && !quoted && s.substr(i, sep.size()) == sep) {
      parts.push_back(trim(s.substr(from, i - from)));
      from = i + sep.size();
      i = from - 1;
    }
  }
  parts.push_back(trim(s.substr(from)));
  return parts;
}

// `type` without a trailing `?` and enclosing parentheses; `optional` set
// when it had the `?`.
std::string_view bare(std::string_view type, bool& optional) {
  type = trim(type);
  optional = !type.empty() && type.back() == '?';
  if (optional) {
    type.remove_suffix(1);
  }
  if (type.size() >= 2 && type.front() == '(' && type.back() == ')') {
    type = type.substr(1, type.size() - 2);
  }
  return trim(type);
}

std::vector<std::string_view> alternatives(std::string_view type) {
  std::vector<std::string_view> out;
  for (const std::string_view bar : {kBar, std::string_view{"|"}}) {
    if (const auto parts = split_top(type, bar); parts.size() > 1) {
      return parts;
    }
  }
  out.push_back(type);
  return out;
}

// The argument text of `Name[...]`, or nullopt when `type` is not `Name[`.
std::optional<std::string_view> arguments(std::string_view type, std::string_view name) {
  if (type.size() > name.size() + 1 && type.substr(0, name.size()) == name && type[name.size()] == '[' &&
      type.back() == ']') {
    return type.substr(name.size() + 1, type.size() - name.size() - 2);
  }
  return std::nullopt;
}

bool is_expression(const ConfigNode& v) noexcept {
  if (v.kind != NodeKind::string) {
    return false;
  }
  const std::size_t colons = v.text.find("::");
  return colons != std::string::npos && colons > 0 &&
         std::all_of(v.text.begin(), v.text.begin() + static_cast<std::ptrdiff_t>(colons),
                     [](char c) { return (c >= 'a' && c <= 'z') || c == '_'; });
}

bool numeric_text(const ConfigNode& v) noexcept {
  return v.kind == NodeKind::number || (v.kind == NodeKind::string && is_json_number(v.text));
}

bool fits_integer(const ConfigNode& v) noexcept {
  return numeric_text(v) && v.text.find_first_of(".eE") == std::string::npos;
}

bool fits_boolean(const ConfigNode& v) {
  if (v.kind == NodeKind::boolean) {
    return true;
  }
  std::string lower = v.text;
  std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return std::tolower(c); });
  const bool word = lower == "true" || lower == "false" || lower == "yes" || lower == "no" || lower == "on" ||
                    lower == "off" || lower == "1" || lower == "0";
  return v.is_scalar() && v.kind != NodeKind::null && word;
}

bool fits(std::string_view type, const ConfigNode& v);

bool fits_items(std::string_view element, const ConfigNode& v) {
  if (v.kind == NodeKind::string) {
    return true;  // LibreLane splits one string into a list
  }
  return v.kind == NodeKind::list &&
         std::all_of(v.items.begin(), v.items.end(), [&](const ConfigNode& item) { return fits(element, item); });
}

bool fits_tuple(std::string_view args, const ConfigNode& v) {
  if (v.kind == NodeKind::string) {
    return true;
  }
  const auto types = split_top(args, ",");
  if (v.kind != NodeKind::list || v.items.size() != types.size()) {
    return false;
  }
  for (std::size_t i = 0; i < types.size(); ++i) {
    if (!fits(types[i], v.items[i])) {
      return false;
    }
  }
  return true;
}

// A collection type (List, Tuple, Dict, a class); true for a type this build does not know.
bool fits_collection(std::string_view type, const ConfigNode& v) {
  if (const auto element = arguments(type, "List"); element || arguments(type, "list")) {
    return fits_items(element ? *element : *arguments(type, "list"), v);
  }
  if (const auto args = arguments(type, "Tuple")) {
    return fits_tuple(*args, v);
  }
  if (arguments(type, "Dict") || arguments(type, "dict") || type.starts_with("{class}")) {
    return v.kind == NodeKind::mapping;
  }
  return true;  // a type this build does not know
}

// One alternative of a type (no union bar, no `?`).
bool fits_one(std::string_view type, const ConfigNode& v) {
  if (type.size() >= 2 && type.front() == '\'') {
    return v.kind == NodeKind::string && v.text == type.substr(1, type.size() - 2);
  }
  if (type == "bool") {
    return fits_boolean(v);
  }
  if (type == "int") {
    return fits_integer(v);
  }
  if (type == "Decimal" || type == "float") {
    return numeric_text(v);
  }
  if (type == "str" || type == "Path") {
    return v.is_scalar() && v.kind != NodeKind::null;
  }
  return fits_collection(type, v);
}

bool fits(std::string_view type, const ConfigNode& v) {
  bool optional = false;
  const std::string_view base = bare(type, optional);
  if (v.kind == NodeKind::null) {
    return optional;
  }
  if (is_expression(v)) {
    return true;
  }
  const auto alts = alternatives(base);
  return std::any_of(alts.begin(), alts.end(), [&](std::string_view alt) { return fits_one(trim(alt), v); });
}

std::string describe_one(std::string_view type) {
  if (type.size() >= 2 && type.front() == '\'') {
    return std::string{type};
  }
  if (type == "bool") {
    return "a boolean";
  }
  if (type == "int") {
    return "an integer";
  }
  if (type == "Decimal" || type == "float") {
    return "a number";
  }
  if (type == "str" || type == "Path") {
    return type == "str" ? "a string" : "a path";
  }
  if (arguments(type, "List") || arguments(type, "list") || arguments(type, "Tuple")) {
    return "a list";
  }
  return "a dictionary";
}

std::string describe(std::string_view type) {
  bool optional = false;
  const auto alts = alternatives(bare(type, optional));
  std::string out = alts.size() > 1 && alts.front().starts_with("'") ? "one of " : "";
  for (std::size_t i = 0; i < alts.size(); ++i) {
    out += (i == 0 ? "" : alts.front().starts_with("'") ? ", " : " or ") + describe_one(alts[i]);
  }
  return optional ? out + " or nothing" : out;
}

std::string shown(const ConfigNode& v) {
  if (v.kind == NodeKind::list) {
    return "a list";
  }
  if (v.kind == NodeKind::mapping) {
    return "a dictionary";
  }
  return v.kind == NodeKind::null ? std::string{"nothing"} : "\"" + v.text + "\"";
}

}  // namespace

diag::Status check_value(const VariableInfo& info, const ConfigNode& value) {
  if (info.type.empty() || fits(info.type, value)) {
    return diag::Done{};
  }
  return diag::make(codes::kConfigType, info.name + ": " + shown(value) + " is not " + describe(info.type) +
                                            " (LibreLane type " + info.type + ")");
}

namespace {

ConfigNode untyped_value(std::string_view word) {
  if (is_json_number(word)) {
    return ConfigNode::number(std::string{word});
  }
  if (word == "true" || word == "false") {
    return ConfigNode::boolean(word == "true");
  }
  return word == "null" ? ConfigNode::null_value() : ConfigNode::string(std::string{word});
}

ConfigNode boolean_value(std::string_view word) {
  std::string lower{word};
  std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return std::tolower(c); });
  if (lower == "true" || lower == "yes" || lower == "on" || lower == "1") {
    return ConfigNode::boolean(true);
  }
  if (lower == "false" || lower == "no" || lower == "off" || lower == "0") {
    return ConfigNode::boolean(false);
  }
  return ConfigNode::string(std::string{word});
}

diag::Outcome<ConfigNode> typed_value(std::string_view word, std::string_view type);

diag::Outcome<ConfigNode> list_value(std::string_view word, std::string_view element) {
  auto parts = pcell::split_tcl_list(word);
  if (!parts) {
    return diag::make(codes::kConfigType, "\"" + std::string{word} + "\" is not a Tcl list");
  }
  ConfigNode list = ConfigNode::list();
  for (const std::string& part : parts.value()) {
    auto item = typed_value(part, element);
    if (!item) {
      return item.error();
    }
    list.items.push_back(std::move(item).value());
  }
  return list;
}

diag::Outcome<ConfigNode> typed_value(std::string_view word, std::string_view type) {
  bool optional = false;
  const std::string_view first = trim(alternatives(bare(type, optional)).front());
  if (first == "bool") {
    return boolean_value(word);
  }
  if (first == "int" || first == "Decimal" || first == "float") {
    return is_json_number(word) ? ConfigNode::number(std::string{word}) : ConfigNode::string(std::string{word});
  }
  if (const auto element = arguments(first, "List")) {
    return list_value(word, *element);
  }
  if (arguments(first, "Tuple")) {
    return list_value(word, "");
  }
  return first.empty() ? untyped_value(word) : ConfigNode::string(std::string{word});
}

}  // namespace

diag::Outcome<ConfigNode> value_from_word(std::string_view word, const VariableInfo* info) {
  if (info == nullptr || info->type.empty()) {
    return untyped_value(word);
  }
  return typed_value(word, info->type);
}

}  // namespace hefesto::digital::config
