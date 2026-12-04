// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Private: the exact value of a JSON number's text as a decimal
// (sign, significant digits, power of ten), for the exact micron decoding
// of Q-AGENT-15 and the integer checks of the schema validator. No binary
// floating point is involved.
//
// Owner: PROTO (m11-agent-mcp-server design D3).

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace hefesto::mcp::detail {

/// value = (negative ? -1 : 1) * digits * 10^exponent, with `digits`
/// free of leading and trailing zeros ("" for zero, then exponent 0).
struct Decimal {
  bool negative = false;
  std::string digits;
  std::int64_t exponent = 0;

  [[nodiscard]] bool is_zero() const noexcept { return digits.empty(); }
  [[nodiscard]] bool is_integer() const noexcept { return exponent >= 0; }
};

/// The exponent is saturated at +-kMaxExponent (far beyond any value the
/// server accepts), so absurd exponents cannot overflow.
inline constexpr std::int64_t kMaxExponent = 1'000'000'000;

/// Parses a JSON number's text (RFC 8259 grammar); nullopt otherwise.
[[nodiscard]] std::optional<Decimal> parse_decimal(std::string_view text);

/// The value as a 64-bit integer when it is a whole number in range.
[[nodiscard]] std::optional<std::int64_t> to_int64(const Decimal& value);

}  // namespace hefesto::mcp::detail
