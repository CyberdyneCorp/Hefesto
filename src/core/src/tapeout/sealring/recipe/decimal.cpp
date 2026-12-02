// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Decimal sizes (Q-TAPEOUT-41): a finite decimal with at most 6 fractional
// digits and 32 characters, kept exactly as a count of 10^-6 µm; one with
// more than 9 integer digits is over the input limits (TAPEOUT-SEALRING-040).
// Owner: RECIPE.

#include <cstdint>
#include <string>

#include "hefesto/tapeout/sealring/codes.hpp"
#include "hefesto/tapeout/sealring/recipe/limits.hpp"
#include "hefesto/tapeout/sealring/recipe/recipe.hpp"

namespace hefesto::tapeout::sealring {

namespace {

// At most 9 integer digits keep |micro| below 10^15 < 2^53, so the
// conversion to double is exact before the one division.
constexpr std::size_t kMaxIntegerDigits = 9;

bool is_digit(char c) noexcept {
  return c >= '0' && c <= '9';
}

diag::Diagnostic invalid(std::string_view text, std::string_view reason) {
  return diag::make(codes::kSize, "invalid size \"" + std::string{text} + "\": " + std::string{reason});
}

// The digits of the integer and fraction parts of `body` (no sign).
struct Parts {
  std::string_view integer;
  std::string_view fraction;
  bool well_formed = false;
};

Parts split(std::string_view body) {
  Parts parts;
  const auto dot = body.find('.');
  parts.integer = body.substr(0, dot);
  if (dot != std::string_view::npos) {
    parts.fraction = body.substr(dot + 1);
  }
  const auto all_digits = [](std::string_view s) {
    for (const char c : s) {
      if (!is_digit(c)) {
        return false;
      }
    }
    return true;
  };
  parts.well_formed = !(parts.integer.empty() && parts.fraction.empty()) && all_digits(parts.integer) &&
                      all_digits(parts.fraction);
  return parts;
}

// A number too long to hold: over every limit, so the limit's own message
// (validate's texts, with the number as typed).
diag::Diagnostic too_large(std::string_view text, bool negative, Quantity quantity) {
  if (quantity == Quantity::separation) {
    return diag::make(codes::kLimit, "separation " + std::string{text} + " µm is outside 0..1000 µm");
  }
  if (negative) {
    return invalid(text, "must be positive");
  }
  return diag::make(codes::kLimit, "die side " + std::string{text} + " µm exceeds the 50 000 µm limit");
}

std::string_view strip_leading_zeros(std::string_view digits) {
  while (digits.size() > 1 && digits.front() == '0') {
    digits.remove_prefix(1);
  }
  return digits;
}

}  // namespace

double Decimal::to_double() const noexcept {
  return static_cast<double>(micro) / static_cast<double>(kPerMicron);
}

std::string Decimal::to_string() const {
  const std::int64_t magnitude = micro < 0 ? -micro : micro;
  std::string out = micro < 0 ? "-" : "";
  out += std::to_string(magnitude / kPerMicron);
  std::string fraction = std::to_string(magnitude % kPerMicron);
  fraction.insert(0, 6 - fraction.size(), '0');
  while (!fraction.empty() && fraction.back() == '0') {
    fraction.pop_back();
  }
  if (!fraction.empty()) {
    out += "." + fraction;
  }
  return out;
}

diag::Outcome<Decimal> parse_decimal(std::string_view text, Quantity quantity) {
  if (text.size() > limits::kMaxSizeChars) {
    return invalid(text, "more than 32 characters");
  }
  std::string_view body = text;
  const bool negative = !body.empty() && body.front() == '-';
  if (!body.empty() && (body.front() == '-' || body.front() == '+')) {
    body.remove_prefix(1);
  }
  const Parts parts = split(body);
  if (!parts.well_formed) {
    return invalid(text, "not a finite decimal number");
  }
  if (parts.fraction.size() > limits::kMaxFractionDigits) {
    return invalid(text, "more than 6 fractional digits");
  }
  const std::string_view integer = strip_leading_zeros(parts.integer);
  if (integer.size() > kMaxIntegerDigits) {
    return too_large(text, negative, quantity);
  }
  std::int64_t micro = 0;
  for (const char c : integer) {
    micro = micro * 10 + (c - '0');
  }
  std::int64_t fraction = 0;
  for (std::size_t i = 0; i < limits::kMaxFractionDigits; ++i) {
    fraction = fraction * 10 + (i < parts.fraction.size() ? parts.fraction[i] - '0' : 0);
  }
  micro = micro * Decimal::kPerMicron + fraction;
  return Decimal{negative ? -micro : micro};
}

}  // namespace hefesto::tapeout::sealring
