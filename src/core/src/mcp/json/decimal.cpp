// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Exact decimal reading of JSON number text (see decimal.hpp) and the
// number helpers of hefesto/mcp/json/json.hpp that need it.
//
// Owner: PROTO (m11-agent-mcp-server design D3).

#include "mcp/json/decimal.hpp"

#include <algorithm>
#include <limits>

#include "hefesto/mcp/json/json.hpp"

namespace hefesto::mcp::detail {

namespace {

bool is_digit(char c) noexcept {
  return c >= '0' && c <= '9';
}

// Reads the digits at `pos`, appending them to `out`; returns how many.
std::size_t read_digits(std::string_view text, std::size_t& pos, std::string& out) {
  const std::size_t start = pos;
  while (pos < text.size() && is_digit(text[pos])) {
    out += text[pos++];
  }
  return pos - start;
}

// The exponent part after 'e' or 'E', saturated at +-kMaxExponent.
std::optional<std::int64_t> read_exponent(std::string_view text, std::size_t& pos) {
  bool negative = false;
  if (pos < text.size() && (text[pos] == '+' || text[pos] == '-')) {
    negative = text[pos] == '-';
    ++pos;
  }
  const std::size_t start = pos;
  std::int64_t value = 0;
  while (pos < text.size() && is_digit(text[pos])) {
    value = std::min(kMaxExponent, value * 10 + (text[pos] - '0'));
    ++pos;
  }
  if (pos == start) {
    return std::nullopt;
  }
  return negative ? -value : value;
}

void normalize(Decimal& d) {
  const std::size_t first = d.digits.find_first_not_of('0');
  if (first == std::string::npos) {
    d = Decimal{};
    return;
  }
  d.digits.erase(0, first);
  const std::size_t last = d.digits.find_last_not_of('0');
  const std::size_t trailing = d.digits.size() - last - 1;
  d.digits.erase(last + 1);
  d.exponent = std::clamp<std::int64_t>(d.exponent + static_cast<std::int64_t>(trailing), -2 * kMaxExponent,
                                        2 * kMaxExponent);
}

}  // namespace

std::optional<Decimal> parse_decimal(std::string_view text) {
  Decimal d;
  std::size_t pos = 0;
  if (pos < text.size() && text[pos] == '-') {
    d.negative = true;
    ++pos;
  }
  const std::size_t integer_digits = read_digits(text, pos, d.digits);
  if (integer_digits == 0 || (integer_digits > 1 && d.digits.front() == '0')) {
    return std::nullopt;
  }
  if (pos < text.size() && text[pos] == '.') {
    ++pos;
    const std::size_t fraction = read_digits(text, pos, d.digits);
    if (fraction == 0) {
      return std::nullopt;
    }
    d.exponent = -static_cast<std::int64_t>(fraction);
  }
  if (pos < text.size() && (text[pos] == 'e' || text[pos] == 'E')) {
    ++pos;
    const std::optional<std::int64_t> exponent = read_exponent(text, pos);
    if (!exponent) {
      return std::nullopt;
    }
    d.exponent += *exponent;
  }
  if (pos != text.size()) {
    return std::nullopt;
  }
  normalize(d);
  return d;
}

std::optional<std::int64_t> to_int64(const Decimal& value) {
  if (value.is_zero()) {
    return 0;
  }
  if (!value.is_integer() || static_cast<std::int64_t>(value.digits.size()) + value.exponent > 19) {
    return std::nullopt;
  }
  // Accumulate as a negative number so that INT64_MIN fits.
  std::int64_t result = 0;
  constexpr std::int64_t kMin = std::numeric_limits<std::int64_t>::min();
  auto push_digit = [&](int digit) {
    if (result < (kMin + digit) / 10) {
      return false;
    }
    result = result * 10 - digit;
    return true;
  };
  for (const char c : value.digits) {
    if (!push_digit(c - '0')) {
      return std::nullopt;
    }
  }
  for (std::int64_t i = 0; i < value.exponent; ++i) {
    if (!push_digit(0)) {
      return std::nullopt;
    }
  }
  if (value.negative) {
    return result;
  }
  if (result == kMin) {
    return std::nullopt;
  }
  return -result;
}

}  // namespace hefesto::mcp::detail

namespace hefesto::mcp {

bool is_integral_number(const Json& value) {
  if (value.is_number_integer()) {
    return true;
  }
  const std::optional<std::string> text = number_text(value);
  if (!text) {
    return false;
  }
  const std::optional<detail::Decimal> decimal = detail::parse_decimal(*text);
  return decimal && decimal->is_integer();
}

std::optional<std::int64_t> number_as_int64(const Json& value) {
  if (value.is_number_unsigned()) {
    const auto u = value.get<std::uint64_t>();
    return u <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())
               ? std::optional<std::int64_t>{static_cast<std::int64_t>(u)}
               : std::nullopt;
  }
  if (value.is_number_integer()) {
    return value.get<std::int64_t>();
  }
  const std::optional<std::string> text = number_text(value);
  if (!text) {
    return std::nullopt;
  }
  const std::optional<detail::Decimal> decimal = detail::parse_decimal(*text);
  return decimal ? detail::to_int64(*decimal) : std::nullopt;
}

}  // namespace hefesto::mcp
