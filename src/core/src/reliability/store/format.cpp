// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Locale-independent numbers of the reliability run files (design D8).
//
// Owner: IR (store).

#include "hefesto/reliability/store/format.hpp"

#include <array>
#include <charconv>
#include <cmath>
#include <locale>
#include <sstream>
#include <system_error>

namespace hefesto::reliability {

namespace {

std::string format(double value, std::chars_format style, int precision) {
  if (std::isnan(value)) {
    return "nan";
  }
  if (std::isinf(value)) {
    return value < 0 ? "-inf" : "inf";
  }
  std::array<char, 400> buffer{};
  const auto [end, ec] = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value, style, precision);
  return ec == std::errc{} ? std::string(buffer.data(), end) : std::string{"nan"};
}

}  // namespace

std::string format_e6(double value) {
  return format(value, std::chars_format::scientific, 6);
}

std::string format_f4(double value) {
  return format(value, std::chars_format::fixed, 4);
}

std::optional<double> parse_double(std::string_view text) {
  if (text.empty() || text.front() == ' ' || text.front() == '\t' || text.back() == ' ' || text.back() == '\t') {
    return std::nullopt;
  }
  std::istringstream in{std::string{text}};
  in.imbue(std::locale::classic());
  double value = 0.0;
  in >> value;
  if (in.fail() || in.peek() != std::char_traits<char>::eof() || !std::isfinite(value)) {
    return std::nullopt;
  }
  return value;
}

}  // namespace hefesto::reliability
