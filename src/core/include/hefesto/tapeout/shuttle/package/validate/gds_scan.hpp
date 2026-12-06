// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// A bounded structural scan of a written package GDS (design D8): structure
// names, references, the layer/datatype pairs each structure uses, the
// database unit, and the top structures (never referenced). It reads the
// record framing only; geometry is the checklist's. A `.gds.gz` file is
// inflated first, at most 4 GiB.
//
// Owner: PACKAGE.

#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::tapeout::shuttle {

struct GdsStructure {
  std::string name;
  std::vector<std::string> references;               // SREF/AREF names, in order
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
[[nodiscard]] diag::Outcome<GdsScan> scan_gds(std::string bytes);

}  // namespace hefesto::tapeout::shuttle
