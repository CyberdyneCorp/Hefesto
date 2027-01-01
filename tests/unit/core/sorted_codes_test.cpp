// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Compile-time assembly of the area code tables (src/core/src/diag/sorted_codes.hpp):
// a table far larger than any area's still sorts within the compilers'
// default constant evaluation limits. Going over them fails the build of this
// file (Clang 14 stopped at the TAPEOUT table with the former quadratic sort).

#include "diag/sorted_codes.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <string_view>

namespace {

using hefesto::diag::CodeInfo;
using hefesto::diag::Severity;
using hefesto::diag::area_codes::sorted_codes;
using hefesto::diag::area_codes::unique_codes;

constexpr std::size_t kCount = 600;

// "000" to "599", one after the other.
constexpr auto kDigits = [] {
  std::array<char, 3 * kCount> text{};
  for (std::size_t i = 0; i < kCount; ++i) {
    text[3 * i] = static_cast<char>('0' + i / 100);
    text[3 * i + 1] = static_cast<char>('0' + i / 10 % 10);
    text[3 * i + 2] = static_cast<char>('0' + i % 10);
  }
  return text;
}();

struct Rows {
  CodeInfo rows[kCount + 1];
};

// Descending, the worst case of an insertion sort; the last row is the end marker.
constexpr Rows kReversed = [] {
  Rows r{};
  for (std::size_t i = 0; i < kCount; ++i) {
    r.rows[i] = CodeInfo{std::string_view(&kDigits[3 * (kCount - 1 - i)], 3), Severity::error, "summary"};
  }
  return r;
}();

constexpr auto kSorted = sorted_codes(kReversed.rows);
static_assert(unique_codes(kSorted));

}  // namespace

TEST_CASE("A large area code table sorts at compile time", "[cap:hefesto-diagnostics][req:Structured diagnostic records]") {
  REQUIRE(kSorted.size() == kCount);
  CHECK(kSorted.front().code == "000");
  CHECK(kSorted.back().code == "599");
  CHECK(std::is_sorted(kSorted.begin(), kSorted.end(),
                       [](const CodeInfo& a, const CodeInfo& b) { return a.code < b.code; }));
}

TEST_CASE("A code declared twice is found", "[cap:hefesto-diagnostics][req:Structured diagnostic records]") {
  constexpr CodeInfo rows[] = {{"B", Severity::error, ""},
                               {"A", Severity::error, ""},
                               {"B", Severity::warning, ""},
                               {"", Severity::error, ""}};
  STATIC_REQUIRE_FALSE(unique_codes(sorted_codes(rows)));
}
