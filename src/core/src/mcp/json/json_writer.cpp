// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// write_json_line and the number helpers of hefesto/mcp/json/json.hpp
// (design D6, Q-AGENT-15): compact JSON on one line, every control
// character, U+2028 and U+2029 escaped, numbers kept as text written as
// that text.
//
// Owner: PROTO (m11-agent-mcp-server design D3).

#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <locale>
#include <sstream>
#include <string>

#include "hefesto/mcp/json/json.hpp"

namespace hefesto::mcp {

namespace {

constexpr std::string_view kReplacement = "\xEF\xBF\xBD";  // U+FFFD

void append_hex_escape(std::string& out, unsigned code) {
  constexpr std::string_view kHex = "0123456789abcdef";
  out += "\\u";
  for (int shift = 12; shift >= 0; shift -= 4) {
    out += kHex[(code >> static_cast<unsigned>(shift)) & 0xFU];
  }
}

void append_control(std::string& out, unsigned char c) {
  switch (c) {
    case '\n':
      out += "\\n";
      return;
    case '\r':
      out += "\\r";
      return;
    case '\t':
      out += "\\t";
      return;
    case '\b':
      out += "\\b";
      return;
    case '\f':
      out += "\\f";
      return;
    default:
      append_hex_escape(out, c);
      return;
  }
}

// The length of the well-formed UTF-8 sequence starting at `s[i]` (a lead
// byte >= 0x80), or 0 when it is ill-formed.
std::size_t utf8_sequence(std::string_view s, std::size_t i) {
  const auto lead = static_cast<unsigned char>(s[i]);
  std::size_t length = 0;
  unsigned min_second = 0x80;
  unsigned max_second = 0xBF;
  if (lead >= 0xC2 && lead <= 0xDF) {
    length = 2;
  } else if (lead >= 0xE0 && lead <= 0xEF) {
    length = 3;
    min_second = lead == 0xE0 ? 0xA0 : 0x80;
    max_second = lead == 0xED ? 0x9F : 0xBF;
  } else if (lead >= 0xF0 && lead <= 0xF4) {
    length = 4;
    min_second = lead == 0xF0 ? 0x90 : 0x80;
    max_second = lead == 0xF4 ? 0x8F : 0xBF;
  } else {
    return 0;
  }
  if (i + length > s.size()) {
    return 0;
  }
  const auto second = static_cast<unsigned char>(s[i + 1]);
  if (second < min_second || second > max_second) {
    return 0;
  }
  for (std::size_t k = 2; k < length; ++k) {
    const auto next = static_cast<unsigned char>(s[i + k]);
    if (next < 0x80 || next > 0xBF) {
      return 0;
    }
  }
  return length;
}

void append_string(std::string& out, std::string_view s) {
  out += '"';
  for (std::size_t i = 0; i < s.size();) {
    const auto c = static_cast<unsigned char>(s[i]);
    if (c == '"' || c == '\\') {
      out += '\\';
      out += static_cast<char>(c);
      ++i;
    } else if (c < 0x20 || c == 0x7F) {
      append_control(out, c);
      ++i;
    } else if (c < 0x80) {
      out += static_cast<char>(c);
      ++i;
    } else {
      const std::size_t n = utf8_sequence(s, i);
      if (n == 0) {
        out += kReplacement;
        ++i;
      } else if (n == 3 && s.substr(i, 2) == "\xE2\x80" && (s[i + 2] == '\xA8' || s[i + 2] == '\xA9')) {
        append_hex_escape(out, s[i + 2] == '\xA8' ? 0x2028U : 0x2029U);
        i += n;
      } else {
        out.append(s.substr(i, n));
        i += n;
      }
    }
  }
  out += '"';
}

std::string double_text(double value) {
  if (!std::isfinite(value)) {
    return "null";  // JSON has no NaN or infinity
  }
  std::array<char, 64> buffer{};
  const auto [end, ec] = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
  std::string text(buffer.data(), ec == std::errc{} ? end : buffer.data());
  if (text.find_first_of(".eE") == std::string::npos) {
    text += ".0";
  }
  return text;
}

bool is_number_text(const Json& value) {
  return value.is_binary() && value.get_binary().has_subtype() &&
         value.get_binary().subtype() == kNumberTextSubtype;
}

std::string binary_text(const Json& value) {
  const auto& bytes = value.get_binary();
  return std::string(bytes.begin(), bytes.end());
}

void append_value(std::string& out, const Json& value);

void append_binary(std::string& out, const Json& value) {
  if (is_number_text(value)) {
    out += binary_text(value);
    return;
  }
  out += '[';
  bool first = true;
  for (const std::uint8_t byte : value.get_binary()) {
    out += first ? "" : ",";
    out += std::to_string(byte);
    first = false;
  }
  out += ']';
}

void append_object(std::string& out, const Json& value) {
  out += '{';
  bool first = true;
  for (const auto& [key, member] : value.items()) {
    out += first ? "" : ",";
    append_string(out, key);
    out += ':';
    append_value(out, member);
    first = false;
  }
  out += '}';
}

void append_array(std::string& out, const Json& value) {
  out += '[';
  bool first = true;
  for (const Json& element : value) {
    out += first ? "" : ",";
    append_value(out, element);
    first = false;
  }
  out += ']';
}

void append_value(std::string& out, const Json& value) {
  switch (value.type()) {
    case Json::value_t::object:
      append_object(out, value);
      return;
    case Json::value_t::array:
      append_array(out, value);
      return;
    case Json::value_t::string:
      append_string(out, value.get_ref<const std::string&>());
      return;
    case Json::value_t::boolean:
      out += value.get<bool>() ? "true" : "false";
      return;
    case Json::value_t::number_integer:
      out += std::to_string(value.get<std::int64_t>());
      return;
    case Json::value_t::number_unsigned:
      out += std::to_string(value.get<std::uint64_t>());
      return;
    case Json::value_t::number_float:
      out += double_text(value.get<double>());
      return;
    case Json::value_t::binary:
      append_binary(out, value);
      return;
    case Json::value_t::null:
    case Json::value_t::discarded:
      out += "null";
      return;
  }
}

// The JSON number grammar of RFC 8259 section 6.
bool is_json_number(std::string_view t) {
  std::size_t i = 0;
  auto digits = [&] {
    const std::size_t start = i;
    while (i < t.size() && t[i] >= '0' && t[i] <= '9') {
      ++i;
    }
    return i - start;
  };
  if (i < t.size() && t[i] == '-') {
    ++i;
  }
  if (i < t.size() && t[i] == '0') {
    ++i;
  } else if (digits() == 0) {
    return false;
  }
  if (i < t.size() && t[i] == '.') {
    ++i;
    if (digits() == 0) {
      return false;
    }
  }
  if (i < t.size() && (t[i] == 'e' || t[i] == 'E')) {
    ++i;
    if (i < t.size() && (t[i] == '+' || t[i] == '-')) {
      ++i;
    }
    if (digits() == 0) {
      return false;
    }
  }
  return i == t.size();
}

}  // namespace

std::string write_json(const Json& value) {
  std::string out;
  append_value(out, value);
  return out;
}

std::string write_json_line(const Json& value) {
  std::string out = write_json(value);
  out += '\n';
  return out;
}

Json number_from_text(std::string_view text) {
  if (!is_json_number(text)) {
    return Json(nullptr);
  }
  return Json::binary(Json::binary_t::container_type(text.begin(), text.end()), kNumberTextSubtype);
}

bool is_number(const Json& value) noexcept {
  return value.is_number() || is_number_text(value);
}

std::optional<std::string> number_text(const Json& value) {
  if (is_number_text(value)) {
    return binary_text(value);
  }
  if (value.is_number_integer() && value.is_number_unsigned()) {
    return std::to_string(value.get<std::uint64_t>());
  }
  if (value.is_number_integer()) {
    return std::to_string(value.get<std::int64_t>());
  }
  if (value.is_number_float()) {
    const std::string text = double_text(value.get<double>());
    return text == "null" ? std::nullopt : std::optional<std::string>{text};
  }
  return std::nullopt;
}

std::optional<double> number_as_double(const Json& value) {
  if (value.is_number()) {
    return value.get<double>();
  }
  if (!is_number_text(value)) {
    return std::nullopt;
  }
  // std::from_chars(double) needs macOS 26; a classic-locale stream reads
  // the same grammar (the text is a JSON number), saturating at infinity.
  std::istringstream in{binary_text(value)};
  in.imbue(std::locale::classic());
  double result = 0.0;
  in >> result;
  if (in.fail()) {
    const std::string text = binary_text(value);
    return text.front() == '-' ? -HUGE_VAL : HUGE_VAL;
  }
  return result;
}

}  // namespace hefesto::mcp
