// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Shared text helpers of the report readers (digital/reports/text_util.hpp).
//
// Owner: RESULTS.

#include "digital/reports/text_util.hpp"

#include "hefesto/digital/codes.hpp"

namespace hefesto::digital::reports::detail {

namespace {

bool is_space(char c) noexcept {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v';
}

bool is_digit(char c) noexcept {
  return c >= '0' && c <= '9';
}

// Digits from `pos`; returns how many.
std::size_t digits(std::string_view text, std::size_t& pos) noexcept {
  const std::size_t start = pos;
  while (pos < text.size() && is_digit(text[pos])) {
    ++pos;
  }
  return pos - start;
}

// `[+-]?digits[.digits]` from `pos`; false when no digit is present.
bool mantissa(std::string_view text, std::size_t& pos) noexcept {
  if (pos < text.size() && (text[pos] == '+' || text[pos] == '-')) {
    ++pos;
  }
  std::size_t count = digits(text, pos);
  if (pos < text.size() && text[pos] == '.') {
    ++pos;
    count += digits(text, pos);
  }
  return count > 0;
}

}  // namespace

bool Lines::next(std::string_view& line) noexcept {
  if (pos_ >= text_.size()) {
    return false;
  }
  const std::size_t end = text_.find('\n', pos_);
  const std::size_t stop = end == std::string_view::npos ? text_.size() : end;
  line = text_.substr(pos_, stop - pos_);
  if (!line.empty() && line.back() == '\r') {
    line.remove_suffix(1);
  }
  pos_ = end == std::string_view::npos ? text_.size() : end + 1;
  ++number_;
  return true;
}

std::string_view trim(std::string_view text) noexcept {
  while (!text.empty() && is_space(text.front())) {
    text.remove_prefix(1);
  }
  while (!text.empty() && is_space(text.back())) {
    text.remove_suffix(1);
  }
  return text;
}

std::vector<std::string_view> tokens(std::string_view text) {
  std::vector<std::string_view> out;
  std::size_t pos = 0;
  while (pos < text.size()) {
    while (pos < text.size() && is_space(text[pos])) {
      ++pos;
    }
    const std::size_t start = pos;
    while (pos < text.size() && !is_space(text[pos])) {
      ++pos;
    }
    if (pos > start) {
      out.push_back(text.substr(start, pos - start));
    }
  }
  return out;
}

bool is_decimal(std::string_view text) noexcept {
  std::size_t pos = 0;
  return mantissa(text, pos) && pos == text.size();
}

bool is_number(std::string_view text) noexcept {
  std::size_t pos = 0;
  if (!mantissa(text, pos)) {
    return false;
  }
  if (pos < text.size() && (text[pos] == 'e' || text[pos] == 'E')) {
    ++pos;
    if (pos < text.size() && (text[pos] == '+' || text[pos] == '-')) {
      ++pos;
    }
    if (digits(text, pos) == 0) {
      return false;
    }
  }
  return pos == text.size();
}

std::string_view whole_lines(std::string_view text) noexcept {
  const std::size_t last = text.rfind('\n');
  return last == std::string_view::npos ? std::string_view{} : text.substr(0, last + 1);
}

diag::Diagnostic malformed(std::string_view what, std::size_t line, std::string_view problem) {
  return diag::make(codes::kMalformedReport,
                    std::string{what} + " line " + std::to_string(line) + ": " + std::string{problem} +
                        "; the violations before it are kept.");
}

diag::Diagnostic limit_reached(std::string_view what, std::string_view name, std::uint64_t value) {
  return diag::make(codes::kResultLimit, std::string{what} + ": limit " + std::string{name} + " (" +
                                             std::to_string(value) +
                                             ") reached; what was read before is kept and marked truncated.");
}

}  // namespace hefesto::digital::reports::detail
