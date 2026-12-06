// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Input limits of the digital area (Q-DIGITAL-18, approved 2026-12-03;
// design D15): the same fixed values in both magic-compat modes. At a limit
// the operation stops with the group's `-018` code naming the limit and the
// value, and writes nothing. The GDS, LEF, DEF and netlist readers keep their
// own limits. Tests may lower a limit; the product uses the defaults.
//
// Owner: SCAFFOLD (block values; the flow and results limits are added by
// their workstreams in later rounds).

#pragma once

#include <cstddef>
#include <cstdint>

namespace hefesto::digital {

inline constexpr std::uint64_t kKiB = 1024;
inline constexpr std::uint64_t kMiB = 1024 * kKiB;
inline constexpr std::uint64_t kGiB = 1024 * kMiB;

/// A byte count or offset as a size, without a cast: std::uint64_t is
/// std::size_t on LP64 Linux (a cast trips GCC's -Wuseless-cast) and has the
/// same width on macOS and Windows; Hefesto targets 64-bit hosts only.
[[nodiscard]] constexpr std::size_t to_size(std::uint64_t value) noexcept {
  static_assert(sizeof(std::size_t) == sizeof(std::uint64_t), "64-bit hosts only");
  return value;
}

/// The limits of one manifest read ("Block import input limits").
struct ManifestLimits {
  std::uint64_t manifest_bytes = 1 * kMiB;  // block.json
  std::size_t views = 32;                   // views per block
  std::size_t files_per_view = 64;          // files per view (or per corner)
  std::size_t corners_per_view = 64;        // corner keys per view

  friend bool operator==(const ManifestLimits&, const ManifestLimits&) = default;
};

/// The block-side limits of Q-DIGITAL-18 (spec "Block import input limits").
struct Limits {
  ManifestLimits manifest;
  std::uint64_t view_file_bytes = 8 * kGiB;  // one copied view file
  std::uint64_t block_bytes = 32 * kGiB;     // one block in total
  std::size_t lef_pins = 200'000;            // LEF pins per block
  // The LibreLane configuration file read for a MACROS entry.
  std::uint64_t config_bytes = 16 * kMiB;
  std::size_t config_depth = 64;
  std::size_t config_keys = 100'000;
  std::size_t macros_entries = 4'096;
  std::uint64_t stale_property_bytes = 1 * kMiB;  // HEFESTO_BLOCK_STALE value
  // The inflated text of a LEF view read for the checks, the pin map and
  // update (a small .lef.gz may inflate far beyond view_file_bytes).
  std::uint64_t lef_text_bytes = 1 * kGiB;
  std::size_t gds_references = 20'000'000;  // SREF/AREF records kept by the GDS scan

  friend bool operator==(const Limits&, const Limits&) = default;
};

}  // namespace hefesto::digital
