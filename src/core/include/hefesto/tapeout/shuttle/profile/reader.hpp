// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The program profile reader (capability tapeout-shuttle-packages "Program
// profile format", "Package input limits"; Q-TAPEOUT-24; design D5).
//
// The size limit is checked before parsing; the depth, array and string
// limits are checked by a SAX handler while parsing, so an over-limit
// document is never built. Each refusal is a TAPEOUT-SHUTTLE code that names
// the limit. The limits are the same with magic-compat on and off: the
// reader takes no compatibility setting. Members the model does not know are
// kept in ProgramProfile::extra and otherwise ignored.
//
// Owner: PROFILE.

#pragma once

#include <cstddef>
#include <string_view>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/shuttle/profile/profile.hpp"

namespace hefesto::tapeout::shuttle {

/// Q-TAPEOUT-24 limits of one profile document.
struct ProfileLimits {
  std::size_t max_bytes = std::size_t{1} << 20U;  // 1 MiB
  std::size_t max_depth = 32;                      // nested arrays and objects
  std::size_t max_array_items = 4096;
  std::size_t max_string_bytes = 4096;             // string values and member names
};

/// Parses `json` into a profile. Schema errors (missing `id` or `version`,
/// a member of the wrong type, an unknown enumerator) are
/// TAPEOUT-SHUTTLE-106 naming the member's JSON pointer. The profile is not
/// validated beyond its schema: see validate_profile.
[[nodiscard]] diag::Outcome<ProgramProfile> read_profile(std::string_view json,
                                                         const ProfileLimits& limits = {});

/// The JSON name of a generator ("gds.gz", "verilog-blackbox", ...).
[[nodiscard]] std::string_view generator_name(Generator generator) noexcept;

}  // namespace hefesto::tapeout::shuttle
