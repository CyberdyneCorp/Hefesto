// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scalar decoding, resolution and quoting of the info.yaml subset
// (openspec/changes/m13-tapeout-shuttle/design.md D6, Q-TAPEOUT-23).
//
// Owner: META.

#include "tapeout/shuttle/meta/yaml/scalar.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <limits>

namespace hefesto::tapeout::shuttle::yaml::detail {

namespace {

constexpr std::array<std::pair<char, char>, 13> kSimpleEscapes{{
    {'0', '\0'}, {'a', '\a'}, {'b', '\b'}, {'t', '\t'}, {'\t', '\t'}, {'n', '\n'}, {'v', '\v'},
    {'f', '\f'}, {'r', '\r'}, {'e', '\x1b'}, {'"', '"'}, {'/', '/'}, {'\\', '\\'},
}};

void append_utf8(std::uint32_t cp, std::string& out) {
  if (cp < 0x80U) {
    out.push_back(static_cast<char>(cp));
  } else if (cp < 0x800U) {
    out.push_back(static_cast<char>(0xC0U | (cp >> 6U)));
    out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
  } else if (cp < 0x10000U) {
    out.push_back(static_cast<char>(0xE0U | (cp >> 12U)));
    out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
    out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
  } else {
    out.push_back(static_cast<char>(0xF0U | (cp >> 18U)));
    out.push_back(static_cast<char>(0x80U | ((cp >> 12U) & 0x3FU)));
    out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
    out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
  }
}

std::optional<char> simple_escape(char c) noexcept {
  for (const auto& [code, value] : kSimpleEscapes) {
    if (code == c) {
      return value;
    }
  }
  return std::nullopt;
}

/// The code point of `\x`, `\u` or `\U` at inner[i] (the letter), with
/// `consumed` set to the digits read; nullopt when malformed.
std::optional<std::uint32_t> hex_escape(std::string_view inner, std::size_t i, std::size_t& consumed) {
  const char kind = inner[i];
  const std::size_t digits = kind == 'x' ? 2 : (kind == 'u' ? 4 : 8);
  if (i + digits >= inner.size()) {
    return std::nullopt;
  }
  std::uint32_t cp = 0;
  const auto* first = inner.data() + i + 1;
  const auto [ptr, ec] = std::from_chars(first, first + digits, cp, 16);
  if (ec != std::errc{} || ptr != first + digits || cp > 0x10FFFFU || (cp >= 0xD800U && cp <= 0xDFFFU)) {
    return std::nullopt;
  }
  consumed = digits;
  return cp;
}

/// Appends the escape at inner[i] (the character after the backslash);
/// returns the index of its last character, or nullopt.
std::optional<std::size_t> decode_escape(std::string_view inner, std::size_t i, std::string& out) {
  const char c = inner[i];
  if (const auto simple = simple_escape(c)) {
    out.push_back(*simple);
    return i;
  }
  switch (c) {
    case ' ': out.push_back(' '); return i;
    case 'N': append_utf8(0x85U, out); return i;
    case '_': append_utf8(0xA0U, out); return i;
    case 'L': append_utf8(0x2028U, out); return i;
    case 'P': append_utf8(0x2029U, out); return i;
    case 'x':
    case 'u':
    case 'U': {
      std::size_t consumed = 0;
      const auto cp = hex_escape(inner, i, consumed);
      if (!cp) {
        return std::nullopt;
      }
      append_utf8(*cp, out);
      return i + consumed;
    }
    default: return std::nullopt;
  }
}

bool is_control(char c) noexcept {
  const auto u = static_cast<unsigned char>(c);
  return u < 0x20U || u == 0x7FU;
}

bool has_control(std::string_view text) noexcept {
  return std::any_of(text.begin(), text.end(), is_control);
}

bool all_of_set(std::string_view text, std::string_view set) noexcept {
  return text.find_first_not_of(set) == std::string_view::npos;
}

/// Conservative test for anything YAML 1.1 could read as a number, a date
/// or a sexagesimal: a leading digit, sign or dot followed only by number
/// characters. Such strings are always quoted on write.
bool looks_numeric(std::string_view text) noexcept {
  const char c = text.front();
  const bool lead = (c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.';
  return lead && all_of_set(text, "0123456789abcdefABCDEFxXoO_+-.:eE ");
}

bool resolves_special(std::string_view text) noexcept {
  static constexpr std::array<std::string_view, 6> kSpecial{".inf", ".Inf", ".INF", ".nan", ".NaN", ".NAN"};
  if (text == "<<" || text == "=" || resolves_null(text) || resolve_bool(text).has_value()) {
    return true;
  }
  const std::string_view unsigned_text = (text.front() == '-' || text.front() == '+') ? text.substr(1) : text;
  return std::find(kSpecial.begin(), kSpecial.end(), unsigned_text) != kSpecial.end() || looks_numeric(text);
}

bool starts_with_indicator(std::string_view text) noexcept {
  static constexpr std::string_view kIndicators = "-?:,[]{}#&*!|>'\"%@`~";
  return kIndicators.find(text.front()) != std::string_view::npos;
}

std::optional<std::int64_t> parse_digits(std::string_view digits, int base, bool negative) noexcept {
  std::string cleaned;
  cleaned.reserve(digits.size());
  for (const char c : digits) {
    if (c != '_') {
      cleaned.push_back(c);
    }
  }
  if (cleaned.empty()) {
    return std::nullopt;
  }
  std::uint64_t magnitude = 0;
  const auto [ptr, ec] = std::from_chars(cleaned.data(), cleaned.data() + cleaned.size(), magnitude, base);
  if (ec != std::errc{} || ptr != cleaned.data() + cleaned.size()) {
    return std::nullopt;
  }
  const auto limit = static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
  if (magnitude > limit + (negative ? 1U : 0U)) {
    return std::nullopt;
  }
  if (negative) {
    return static_cast<std::int64_t>(0U - magnitude);
  }
  return static_cast<std::int64_t>(magnitude);
}

}  // namespace

bool decode_double(std::string_view inner, std::string& out) {
  out.clear();
  for (std::size_t i = 0; i < inner.size(); ++i) {
    if (inner[i] != '\\') {
      out.push_back(inner[i]);
      continue;
    }
    if (i + 1 >= inner.size()) {
      return false;
    }
    const auto last = decode_escape(inner, i + 1, out);
    if (!last) {
      return false;
    }
    i = *last;
  }
  return true;
}

std::string decode_single(std::string_view inner) {
  std::string out;
  out.reserve(inner.size());
  for (std::size_t i = 0; i < inner.size(); ++i) {
    out.push_back(inner[i]);
    if (inner[i] == '\'') {
      ++i;  // '' is one quote
    }
  }
  return out;
}

bool resolves_null(std::string_view plain) noexcept {
  return plain.empty() || plain == "~" || plain == "null" || plain == "Null" || plain == "NULL";
}

std::optional<bool> resolve_bool(std::string_view plain) noexcept {
  static constexpr std::array<std::string_view, 9> kTrue{"yes", "Yes", "YES", "true", "True", "TRUE", "on", "On", "ON"};
  static constexpr std::array<std::string_view, 9> kFalse{"no", "No", "NO", "false", "False", "FALSE", "off", "Off", "OFF"};
  if (std::find(kTrue.begin(), kTrue.end(), plain) != kTrue.end()) {
    return true;
  }
  if (std::find(kFalse.begin(), kFalse.end(), plain) != kFalse.end()) {
    return false;
  }
  return std::nullopt;
}

std::optional<std::int64_t> resolve_int(std::string_view plain) noexcept {
  if (plain.empty()) {
    return std::nullopt;
  }
  const bool negative = plain.front() == '-';
  std::string_view body = (negative || plain.front() == '+') ? plain.substr(1) : plain;
  if (body.empty() || body.front() < '0' || body.front() > '9') {
    return std::nullopt;
  }
  if (body.starts_with("0x")) {
    return parse_digits(body.substr(2), 16, negative);
  }
  if (body.starts_with("0b")) {
    return parse_digits(body.substr(2), 2, negative);
  }
  if (body.size() > 1 && body.front() == '0') {
    return parse_digits(body.substr(1), 8, negative);
  }
  return parse_digits(body, 10, negative);
}

bool plain_safe(std::string_view text) noexcept {
  if (text.empty() || has_control(text) || text.front() == ' ' || text.back() == ' ' || text.back() == ':') {
    return false;
  }
  if (starts_with_indicator(text) || text.find(": ") != std::string_view::npos ||
      text.find(" #") != std::string_view::npos) {
    return false;
  }
  return !resolves_special(text);
}

std::string double_quoted(std::string_view text) {
  static constexpr std::string_view kHex = "0123456789ABCDEF";
  std::string out = "\"";
  for (const char c : text) {
    const auto u = static_cast<unsigned char>(c);
    if (c == '"' || c == '\\') {
      out.push_back('\\');
      out.push_back(c);
    } else if (c == '\n') {
      out += "\\n";
    } else if (c == '\t') {
      out += "\\t";
    } else if (is_control(c)) {
      out += "\\x";
      out.push_back(kHex[u >> 4U]);
      out.push_back(kHex[u & 0xFU]);
    } else {
      out.push_back(c);
    }
  }
  out.push_back('"');
  return out;
}

std::string format_value(const Scalar& value, ScalarStyle original) {
  switch (value.type) {
    case Scalar::Type::integer: return std::to_string(value.integer);
    case Scalar::Type::boolean: return value.boolean ? "true" : "false";
    case Scalar::Type::string: break;
  }
  const std::string_view text = value.text;
  if (original == ScalarStyle::plain && plain_safe(text)) {
    return std::string{text};
  }
  if (original == ScalarStyle::single_quoted && !has_control(text)) {
    std::string out = "'";
    for (const char c : text) {
      out.push_back(c);
      if (c == '\'') {
        out.push_back('\'');
      }
    }
    out.push_back('\'');
    return out;
  }
  return double_quoted(text);
}

std::string format_key(std::string_view key) {
  return plain_safe(key) ? std::string{key} : double_quoted(key);
}

}  // namespace hefesto::tapeout::shuttle::yaml::detail
