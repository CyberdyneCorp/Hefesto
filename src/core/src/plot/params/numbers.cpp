// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: PLOTCMD.

#include "plot/params/numbers.hpp"

#include <array>
#include <charconv>
#include <cstdint>
#include <limits>

namespace hefesto::plot::detail {

bool magic_is_int(std::string_view text) noexcept {
  if (!text.empty() && (text.front() == '-' || text.front() == '+')) {
    text.remove_prefix(1);
  }
  for (const char c : text) {
    if (c < '0' || c > '9') {
      return false;
    }
  }
  return true;
}

int magic_atoi(std::string_view text) noexcept {
  std::size_t i = 0;
  while (i < text.size() && (text[i] == ' ' || (text[i] >= '\t' && text[i] <= '\r'))) {
    ++i;
  }
  bool negative = false;
  if (i < text.size() && (text[i] == '-' || text[i] == '+')) {
    negative = text[i] == '-';
    ++i;
  }
  constexpr std::uint64_t kMaxMagnitude = std::uint64_t{1} << 63U;  // |LONG_MIN|
  std::uint64_t magnitude = 0;
  for (; i < text.size() && text[i] >= '0' && text[i] <= '9'; ++i) {
    const auto digit = static_cast<std::uint64_t>(text[i] - '0');
    if (magnitude > (kMaxMagnitude - digit) / 10) {
      magnitude = kMaxMagnitude;  // strtol saturates
      break;
    }
    magnitude = magnitude * 10 + digit;
  }
  std::int64_t value = 0;
  if (negative) {
    value = magnitude >= kMaxMagnitude ? std::numeric_limits<std::int64_t>::min()
                                       : -static_cast<std::int64_t>(magnitude);
  } else {
    value = magnitude >= kMaxMagnitude ? std::numeric_limits<std::int64_t>::max()
                                       : static_cast<std::int64_t>(magnitude);
  }
  return static_cast<int>(static_cast<std::uint32_t>(static_cast<std::uint64_t>(value)));
}

std::string fixed3(double value) {
  std::array<char, 400> buffer{};
  const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value, std::chars_format::fixed, 3);
  return std::string{buffer.data(), result.ptr};
}

}  // namespace hefesto::plot::detail
