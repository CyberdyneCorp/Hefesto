// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Internal to digital/reports and digital/results: line splitting, trimming,
// decimal checks and the DIGITAL-RESULT-001 / -018 diagnostics shared by
// the report readers.
//
// Owner: RESULTS.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"

namespace hefesto::digital::reports::detail {

/// Splits `text` at LF; a trailing CR is removed from each line. A final
/// line without LF is kept.
class Lines {
 public:
  explicit Lines(std::string_view text) noexcept : text_(text) {}
  /// The next line, or false at the end.
  bool next(std::string_view& line) noexcept;
  /// 1-based number of the line next() returned last.
  [[nodiscard]] std::size_t number() const noexcept { return number_; }

 private:
  std::string_view text_;
  std::size_t pos_ = 0;
  std::size_t number_ = 0;
};

[[nodiscard]] std::string_view trim(std::string_view text) noexcept;
/// Whitespace-separated tokens.
[[nodiscard]] std::vector<std::string_view> tokens(std::string_view text);
/// `[+-]?digits[.digits]` or `[+-]?.digits` (no exponent).
[[nodiscard]] bool is_decimal(std::string_view text) noexcept;
/// A decimal with an optional exponent (`1e-3`), as KLayout and OpenROAD may write.
[[nodiscard]] bool is_number(std::string_view text) noexcept;
/// The text cut after its last LF (a byte-limited read keeps whole lines).
[[nodiscard]] std::string_view whole_lines(std::string_view text) noexcept;

/// DIGITAL-RESULT-001: `<what> line <n>: <problem>`.
[[nodiscard]] diag::Diagnostic malformed(std::string_view what, std::size_t line, std::string_view problem);
/// DIGITAL-RESULT-018: `<what>: limit <name> (<value>) reached; ...`.
[[nodiscard]] diag::Diagnostic limit_reached(std::string_view what, std::string_view name, std::uint64_t value);

}  // namespace hefesto::digital::reports::detail
