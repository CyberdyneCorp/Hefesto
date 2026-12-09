// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// A bounded structural scan of a written package GDS (design D8): structure
// names, references, the layer/datatype pairs each structure uses, the
// database unit, and the top structures (never referenced). It reads the
// record framing only, streamed record by record; geometry is the
// checklist's. Limits (crafted input, Q-TAPEOUT-246): a plain file of at
// most 4 GiB is read from disk as it is scanned; a `.gds.gz` file of at most
// 1 GiB is held compressed and inflated as it is scanned, at most 4 GiB; the
// structure table (structure names, distinct reference names per structure,
// layer/datatype pairs) may take at most 256 MiB (TAPEOUT-SHUTTLE-331).
//
// Owner: PACKAGE.

#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::gds {
class ByteSource;
}  // namespace hefesto::gds

namespace hefesto::tapeout::shuttle {

/// The limits of the scan (see the header comment).
inline constexpr std::uint64_t kMaxScanFileBytes = std::uint64_t{4} << 30U;
inline constexpr std::uint64_t kMaxScanCompressedBytes = std::uint64_t{1} << 30U;
inline constexpr std::uint64_t kMaxScanInflatedBytes = std::uint64_t{4} << 30U;
inline constexpr std::uint64_t kMaxScanTableBytes = std::uint64_t{256} << 20U;

struct GdsStructure {
  std::string name;
  std::map<std::string, std::size_t, std::less<>> references;  // SREF/AREF name -> how many
  std::set<std::pair<std::int32_t, std::int32_t>> layers;  // (layer, datatype or texttype)
};

struct GdsScan {
  double database_unit_m = 0.0;  // meters per database unit (UNITS second value)
  std::vector<GdsStructure> structures;

  /// The structures no other structure references, in file order.
  [[nodiscard]] std::vector<std::string> tops() const;
  /// How many times `name` is referenced in the whole library.
  [[nodiscard]] std::size_t reference_count(std::string_view name) const;
  /// Every layer/datatype pair used by any structure.
  [[nodiscard]] std::set<std::pair<std::int32_t, std::int32_t>> all_layers() const;
};

/// Scans `bytes` (gzip data is inflated first); TAPEOUT-SHUTTLE-324 when the
/// stream is malformed.
/// Scans the GDSII records of `source` (already inflated); the structure
/// table may take at most `max_table_bytes`.
[[nodiscard]] diag::Outcome<GdsScan> scan_gds(gds::ByteSource& source,
                                              std::uint64_t max_table_bytes = kMaxScanTableBytes);
/// Scans `bytes`, a GDS stream or its gzip form.
[[nodiscard]] diag::Outcome<GdsScan> scan_gds(std::string bytes);
/// Scans the file at `path` (plain or gzip) within the limits above.
[[nodiscard]] diag::Outcome<GdsScan> scan_gds_file(const std::filesystem::path& path);

}  // namespace hefesto::tapeout::shuttle
