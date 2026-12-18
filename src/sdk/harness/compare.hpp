// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The comparisons behind expect_layout_equal and expect_diagnostics
// (Q-PLUGIN-66):
//   - a saved `.mag` equals its golden file byte for byte, except the
//     `timestamp` line, which holds the save time; the first differing line
//     is reported with its number and both texts;
//   - each line of a golden JSON Lines file is a diagnostic whose members
//     (severity, code, text, location, related; any subset) equal the same
//     members of the diagnostic emitted at the same position, and the counts
//     are equal. Members a golden line leaves out are not compared.
//
// Owner: HARNESS.

#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace hefesto::plugin_test {

struct LineDifference {
  std::size_t line = 0;   // 1-based
  std::string expected;   // the golden line ("<end of file>" past the end)
  std::string actual;     // the saved line
};

/// The first line where `actual` differs from `expected`; `timestamp `
/// lines compare equal to each other.
[[nodiscard]] std::optional<LineDifference> first_layout_difference(std::string_view expected, std::string_view actual);

/// "line N: expected `...`, got `...`".
[[nodiscard]] std::string describe(const LineDifference& difference);

/// Nullopt when `emitted` (hefesto-cli --diagnostics=json output; lines
/// that are not JSON objects are skipped) matches `golden`; else what
/// differs first. A golden line that is not a JSON object is an error too.
[[nodiscard]] std::optional<std::string> diagnostics_mismatch(std::string_view golden, std::string_view emitted);

/// True when `code` is one of the diagnostics in `emitted` (as above).
[[nodiscard]] bool emitted_code(std::string_view emitted, std::string_view code);

}  // namespace hefesto::plugin_test
