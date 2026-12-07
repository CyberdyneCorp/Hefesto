// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// SemVer 2.0.0 versions and the npm range subset of plugin manifests
// (capability plugin-packaging-and-distribution, Requirement "Manifest
// format": `*`, `x.y.z`, `^x.y.z`, `~x.y.z`, comparators `>= > <= <` joined
// by spaces (AND), and `||` (OR); openspec/changes/m13-plugins design D8,
// task 5.2).
//
// Pre-release rule (npm's default): a version with a pre-release tag
// satisfies a comparator set only when one comparator the user wrote in that
// set names the same major.minor.patch with a pre-release tag; the upper
// bounds that `^` and `~` imply never admit one.
//
// Owner: MANIFEST (m13-plugins design D3).

#pragma once

#include <compare>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hefesto::plugin::manifest {

/// Longest version or range text accepted (crafted-input bound).
inline constexpr std::size_t kMaxVersionText = 256;
inline constexpr std::size_t kMaxRangeText = 1024;
/// Most `||` alternatives in one range, and comparators in one alternative.
inline constexpr std::size_t kMaxRangeSets = 64;
inline constexpr std::size_t kMaxRangeComparators = 64;
/// Most alternatives an intersection may produce.
inline constexpr std::size_t kMaxIntersectionSets = 4096;

struct SemVer {
  std::uint64_t major = 0;
  std::uint64_t minor = 0;
  std::uint64_t patch = 0;
  std::vector<std::string> prerelease;  // dot-separated identifiers
  std::string build;                    // metadata after '+'; ignored by comparisons

  /// Strict SemVer 2.0.0 (no leading zeros, no 'v' prefix, no partial
  /// versions); nullopt when `text` is not one.
  [[nodiscard]] static std::optional<SemVer> parse(std::string_view text);
  [[nodiscard]] std::string to_string() const;
  [[nodiscard]] bool is_prerelease() const noexcept { return !prerelease.empty(); }
  [[nodiscard]] bool same_core(const SemVer& other) const noexcept {
    return major == other.major && minor == other.minor && patch == other.patch;
  }

  /// SemVer precedence (section 11); build metadata is ignored.
  friend std::strong_ordering operator<=>(const SemVer& a, const SemVer& b);
  friend bool operator==(const SemVer& a, const SemVer& b) { return (a <=> b) == 0; }
};

enum class Op : std::uint8_t { eq, lt, le, gt, ge };

struct Comparator {
  Op op = Op::eq;
  SemVer version;
  /// Written by the user (as opposed to the upper bound implied by ^ or ~);
  /// only these admit pre-release versions.
  bool explicit_bound = true;

  [[nodiscard]] bool test(const SemVer& v) const;
};

class Range {
 public:
  /// The range `*`.
  Range();
  /// nullopt when `text` is not in the grammar or passes a cap.
  [[nodiscard]] static std::optional<Range> parse(std::string_view text);

  [[nodiscard]] bool contains(const SemVer& v) const;
  /// The range of versions in both; nullopt when the result would pass
  /// kMaxIntersectionSets alternatives.
  [[nodiscard]] static std::optional<Range> intersect(const Range& a, const Range& b);
  /// The canonical text (comparators as parsed, desugared).
  [[nodiscard]] std::string to_string() const;
  /// Every alternative, each an AND of comparators (empty = any version).
  [[nodiscard]] const std::vector<std::vector<Comparator>>& sets() const noexcept { return sets_; }

 private:
  std::vector<std::vector<Comparator>> sets_;
};

}  // namespace hefesto::plugin::manifest
