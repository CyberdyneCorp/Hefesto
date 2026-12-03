// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Profile validation (capability tapeout-shuttle-packages "Program profile
// format", "Package input limits"; Q-TAPEOUT-24; design D4): the rules a
// parsed profile must meet before use. The first broken rule is returned.
//
// Owner: PROFILE.

#pragma once

#include <cstddef>
#include <string_view>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/shuttle/profile/profile.hpp"

namespace hefesto::pdk {
class Catalog;
}  // namespace hefesto::pdk

namespace hefesto::tapeout::shuttle {

/// Q-TAPEOUT-24 limits of package paths.
struct PackagePathLimits {
  std::size_t max_segment_bytes = 255;
  std::size_t max_path_bytes = 1024;
  std::size_t max_entries = 256;
};

/// Checks one package path template (or copy source): relative,
/// `/`-separated, no `..`, `.` or empty segment, no NUL, backslash or colon,
/// segment and total lengths. TAPEOUT-SHUTTLE-108 naming the path and the
/// rule it breaks.
[[nodiscard]] diag::Status check_package_path(std::string_view path, const PackagePathLimits& limits = {});

/// Validates `profile`:
/// - `id` non-empty, `version` >= 1 (TAPEOUT-SHUTTLE-106);
/// - the PDK family is in `catalog` and manufacturable, and every variant
///   belongs to it (TAPEOUT-SHUTTLE-107); a null `catalog` means
///   pdk::Catalog::builtin();
/// - the top rule has exactly one form with non-empty names (-111);
/// - at most 256 package entries (-109), each path and copy source passing
///   check_package_path (-108);
/// - unique aliases (none equal to the id), slot names, check ids and
///   package paths (-110).
[[nodiscard]] diag::Status validate_profile(const ProgramProfile& profile, const pdk::Catalog* catalog = nullptr,
                                            const PackagePathLimits& limits = {});

}  // namespace hefesto::tapeout::shuttle
