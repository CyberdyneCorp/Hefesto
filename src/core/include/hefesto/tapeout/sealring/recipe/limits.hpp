// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The input limits of seal ring generation (capability tapeout-seal-ring
// "Seal ring input limits", Q-TAPEOUT-41; openspec/changes/
// m13-tapeout-sealring design.md D13), the same in both magic-compat modes.
//
// Owner: RECIPE.

#pragma once

#include <cstdint>
#include <string>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/sealring/recipe/recipe.hpp"

namespace hefesto::tapeout::sealring::limits {

/// Each die side, after the recipe's ring is added.
inline constexpr Decimal kMaxSide = Decimal::microns(50'000);
/// The extra separation of the IHP recipe.
inline constexpr Decimal kMaxSeparation = Decimal::microns(1'000);
/// Characters of a size and its fractional digits.
inline constexpr std::size_t kMaxSizeChars = 32;
inline constexpr std::size_t kMaxFractionDigits = 6;
/// Each template or script file, and all the files read for one ring.
inline constexpr std::uint64_t kMaxFileBytes = std::uint64_t{4} << 20U;
inline constexpr std::uint64_t kMaxRingBytes = std::uint64_t{64} << 20U;

/// The bytes read so far for one ring.
struct FileBudget {
  std::uint64_t used = 0;
  std::uint64_t per_file = kMaxFileBytes;
  std::uint64_t total = kMaxRingBytes;
};

/// Reads one template or script file under the caps: TAPEOUT-SEALRING-010
/// naming a missing file, TAPEOUT-SEALRING-040 naming a file over 4 MiB or
/// the ring over 64 MiB.
[[nodiscard]] diag::Outcome<std::string> read_capped(platform::FileSystem& fs, const platform::Path& path,
                                                     FileBudget& budget);

}  // namespace hefesto::tapeout::sealring::limits
