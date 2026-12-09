// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Semantic Versioning 2.0.0 (https://semver.org) for update manifests
// (Q-TAPEOUT-136: beta builds are `-beta.N`).
//
// Owner: UPDATE.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hefesto::ops::update {

struct SemVer {
  std::uint64_t major = 0;
  std::uint64_t minor = 0;
  std::uint64_t patch = 0;
  std::vector<std::string> prerelease;  // dot-separated identifiers
  std::string build;                    // ignored by precedence

  friend bool operator==(const SemVer&, const SemVer&) = default;
};

/// Parses `MAJOR.MINOR.PATCH[-pre][+build]` (no leading zeros in numeric
/// parts, identifiers of [0-9A-Za-z-]); nullopt otherwise.
[[nodiscard]] std::optional<SemVer> parse_semver(std::string_view text);

/// Precedence (SemVer 2.0 section 11): negative, zero or positive.
[[nodiscard]] int compare(const SemVer& a, const SemVer& b);

/// Compares dotted numeric versions ("14.5" against "14.0"); nullopt when
/// either is not of that form.
[[nodiscard]] std::optional<int> compare_dotted(std::string_view a, std::string_view b);

}  // namespace hefesto::ops::update
