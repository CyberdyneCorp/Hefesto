// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Helpers shared by the GDS and OASIS scanners of the structural pass:
// the structure-count and name-length caps (Q-TAPEOUT-63), the malformed
// stream diagnostic and saturating 64-bit point arithmetic.
//
// Owner: STRUCT (openspec/changes/m13-tapeout-signoff design D3, D5).

#pragma once

#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/signoff/structure/elements.hpp"
#include "hefesto/tapeout/signoff/structure/scan.hpp"

namespace hefesto::tapeout::signoff::structure {

inline constexpr std::string_view kMalformedCode = "TAPEOUT-SIGNOFF-100";
inline constexpr std::string_view kStructureCapCode = "TAPEOUT-SIGNOFF-101";
inline constexpr std::string_view kNameCapCode = "TAPEOUT-SIGNOFF-102";
inline constexpr std::string_view kOasisCode = "TAPEOUT-SIGNOFF-104";
inline constexpr std::string_view kListInstancesCode = "TAPEOUT-SIGNOFF-105";

[[nodiscard]] inline diag::Diagnostic malformed(std::uint64_t offset, std::string_view what) {
  return diag::make(kMalformedCode, "The GDS stream is malformed at byte position " + std::to_string(offset) + ": " +
                                        std::string(what) + ".");
}

/// TAPEOUT-SIGNOFF-101: more than `max` structures, defined or only
/// referenced.
[[nodiscard]] inline diag::Diagnostic structure_cap(std::size_t max) {
  return diag::make(kStructureCapCode, "The input has more than " + std::to_string(max) +
                                           " structures (defined or referenced), the structural pass limit.");
}

/// Counts structures and checks name lengths against ScanLimits.
class NameLimiter {
 public:
  explicit NameLimiter(const ScanLimits& limits) : limits_(limits) {}

  /// A new structure named `name`: TAPEOUT-SIGNOFF-101 past the structure
  /// cap, TAPEOUT-SIGNOFF-102 past the name cap.
  [[nodiscard]] diag::Status structure(std::string_view name) {
    if (++structures_ > limits_.max_structures) {
      return structure_cap(limits_.max_structures);
    }
    return reference(name);
  }

  /// A name read in a reference: TAPEOUT-SIGNOFF-102 past the name cap.
  [[nodiscard]] diag::Status reference(std::string_view name) const {
    if (name.size() > limits_.max_name_bytes) {
      return diag::make(kNameCapCode, "A structure name of " + std::to_string(name.size()) +
                                          " bytes exceeds the structural pass limit of " +
                                          std::to_string(limits_.max_name_bytes) + " bytes.");
    }
    return diag::Done{};
  }

 private:
  const ScanLimits& limits_;
  std::size_t structures_ = 0;
};

/// a + b, saturated to the int64 range.
[[nodiscard]] inline std::int64_t sat_add(std::int64_t a, std::int64_t b) noexcept {
  std::int64_t out = 0;
  if (__builtin_add_overflow(a, b, &out)) {
    return b > 0 ? std::numeric_limits<std::int64_t>::max() : std::numeric_limits<std::int64_t>::min();
  }
  return out;
}

/// a - b, saturated to the int64 range.
[[nodiscard]] inline std::int64_t sat_sub(std::int64_t a, std::int64_t b) noexcept {
  std::int64_t out = 0;
  if (__builtin_sub_overflow(a, b, &out)) {
    return b < 0 ? std::numeric_limits<std::int64_t>::max() : std::numeric_limits<std::int64_t>::min();
  }
  return out;
}

/// n * a, saturated to the int64 range (n >= 0).
[[nodiscard]] inline std::int64_t sat_mul(std::uint64_t n, std::int64_t a) noexcept {
  std::int64_t out = 0;
  if (n > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) ||
      __builtin_mul_overflow(static_cast<std::int64_t>(n), a, &out)) {
    if (a == 0 || n == 0) {
      return 0;
    }
    return a > 0 ? std::numeric_limits<std::int64_t>::max() : std::numeric_limits<std::int64_t>::min();
  }
  return out;
}

[[nodiscard]] inline Point sat_add(Point a, Point b) noexcept {
  return Point{sat_add(a.x, b.x), sat_add(a.y, b.y)};
}

}  // namespace hefesto::tapeout::signoff::structure
