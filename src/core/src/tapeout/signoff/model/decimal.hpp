// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// A locale-independent decimal parser for the sign-off readers (`.lyrdb`
// coordinates, LEF and DEF numbers): std::from_chars for double is not
// available on the macOS deployment target.
//
// Owner: KLAYOUT (shared with PINS).

#pragma once

#include <cmath>
#include <locale>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>

namespace hefesto::tapeout::signoff::detail {

/// The finite number `text` holds in full ("1.5", "-2e3"), else nullopt.
[[nodiscard]] inline std::optional<double> parse_decimal(std::string_view text) {
  if (text.empty() || text.size() > 64 || text.front() == '+' || text.front() == ' ') {
    return std::nullopt;
  }
  std::istringstream in{std::string{text}};
  in.imbue(std::locale::classic());
  double value = 0;
  in >> value;
  if (in.fail() || !in.eof() || !std::isfinite(value)) {
    return std::nullopt;
  }
  return value;
}

}  // namespace hefesto::tapeout::signoff::detail
