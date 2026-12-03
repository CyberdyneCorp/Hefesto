// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The streaming sources of the sign-off structural pass (capability
// tapeout-signoff-checklist "Sign-off run isolation and execution",
// "Sign-off input identity and freshness", "Sign-off input safety and
// limits"; openspec/changes/m13-tapeout-signoff design D5, D13,
// Q-TAPEOUT-53, Q-TAPEOUT-58, Q-TAPEOUT-63).
//
// - scan_gds reads GDSII records with gds/stream's RecordReader over any
//   gds::ByteSource: a plain file, or a gzip one through gds::open_source /
//   gds::make_gzip_source (the gds-read record framing and the inflate cap
//   apply). It keeps one element's records at a time.
// - scan_oasis decodes OASIS with the M6 codec (oasis/codec/decoder.hpp) in
//   two passes over the source: the first collects the name tables (a cell
//   or placement may name a cell by a reference number defined later), the
//   second reports the cells. A shape repetition of at most
//   kMaxExpandedRepetition instances is reported once per instance; a larger
//   grid repetition is reported by its extreme instances and the first step
//   along each axis, which keeps the bounding box and the grid check exact
//   without expanding it. A larger list repetition is reported by its first
//   instance and the instances at its extreme x and y offsets (at most
//   five), which keeps the bounding box exact; the grid check sees those
//   instances only (Q-TAPEOUT-95). A placement repetition is a Lattice
//   (grid types) or, for list types, one reference per reported instance,
//   so the table never holds one reference per list instance.
//   Both passes charge every list instance the decoder hands over (a modal
//   repetition reused by a one-byte element included) against
//   ScanLimits::max_list_instances (TAPEOUT-SIGNOFF-105, Q-TAPEOUT-95).
// - scan_input picks the format by the first bytes (the OASIS magic, else
//   GDS) and rewinds the source.
//
// Both enforce the structure-count and name-length caps of ScanLimits
// (TAPEOUT-SIGNOFF-101, -102) before calling the sink; the table builder
// also counts the names only references introduce against the structure
// cap (Q-TAPEOUT-95).
//
// Owner: STRUCT (design D3).

#pragma once

#include <cstddef>
#include <cstdint>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/signoff/structure/elements.hpp"

namespace hefesto::gds {
class ByteSource;
}

namespace hefesto::tapeout::signoff::structure {

/// The caps of the structural pass (Q-TAPEOUT-63).
struct ScanLimits {
  std::size_t max_structures = 1'000'000;  // TAPEOUT-SIGNOFF-101
  std::size_t max_name_bytes = 65'535;     // TAPEOUT-SIGNOFF-102
  std::size_t max_offenders = 100'000;     // listed per item; the rest counted (TAPEOUT-SIGNOFF-103)
  /// OASIS list-repetition instances decoded per pass (TAPEOUT-SIGNOFF-105).
  std::uint64_t max_list_instances = 1'000'000'000;
};

/// The largest OASIS shape repetition reported instance by instance.
inline constexpr std::uint64_t kMaxExpandedRepetition = 16;

enum class InputFormat : std::uint8_t { gds, oasis };

/// The format of `source` by its first bytes; the source is rewound to 0.
[[nodiscard]] diag::Outcome<InputFormat> detect_format(gds::ByteSource& source);

[[nodiscard]] diag::Status scan_gds(gds::ByteSource& source, const ScanLimits& limits, ElementSink& sink);
[[nodiscard]] diag::Status scan_oasis(gds::ByteSource& source, const ScanLimits& limits, ElementSink& sink);
/// detect_format, then scan_gds or scan_oasis.
[[nodiscard]] diag::Status scan_input(gds::ByteSource& source, const ScanLimits& limits, ElementSink& sink);

}  // namespace hefesto::tapeout::signoff::structure
