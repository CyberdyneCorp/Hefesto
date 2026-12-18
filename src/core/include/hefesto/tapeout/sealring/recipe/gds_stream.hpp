// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Hefesto's own GDS stream of a ring written as a GDS-backed vendor view
// (round 3: the gf180mcu ring, design D7 and Q-TAPEOUT-301; the IHP PCell
// ring, task 6.4 and Q-TAPEOUT-13): one structure holding flat boundaries
// and texts, database unit 1 nm, streamed to the file in chunks so a ring
// at the 50 000 µm side limit is never held whole in memory (D16), and the
// `.mag` vendor view (FIXED_BBOX, GDS_FILE, GDS_START, GDS_END) that
// `gds write` copies verbatim. No KLayout (P-18).
//
// Owner: RECIPE (shared by GF and IHP).

#pragma once

#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>

#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/sealring/recipe/recipe.hpp"

namespace hefesto::tapeout::sealring {

/// A GDS layer and datatype.
struct GdsLayer {
  std::int16_t layer = 0;
  std::int16_t datatype = 0;

  friend constexpr bool operator==(const GdsLayer&, const GdsLayer&) = default;
};

/// Receives each shape in nm (a polygon's points without the closing repeat;
/// a rectangle as its four corners counterclockwise from the lower left).
using ShapeSink = std::function<void(GdsLayer, std::span<const db::Point>)>;
/// Produces every shape of a ring into the sink it is given.
using ShapeSource = std::function<void(const ShapeSink&)>;

/// A text element: layer/texttype, position in nm, string.
struct StreamText {
  GdsLayer layer;
  db::Point at;
  std::string text;
};

/// The GDS_START/GDS_END offsets of the structure body (after its STRNAME
/// record, through ENDSTR) in the stream.
struct StreamSpan {
  std::int64_t start = 0;
  std::int64_t end = 0;
};

/// Receives the stream in order, in chunks of at most 1 MiB.
using ByteSink = std::function<diag::Status(std::string_view)>;

/// The stream: library and one structure named `structure`, every shape of
/// `shapes` then `texts`, dates 1970-01-01 (the comparators mask them).
/// Stops at the first sink failure or when `cancel` is requested
/// (UI-INTERRUPT-001).
[[nodiscard]] diag::Outcome<StreamSpan> write_gds_stream(std::string_view structure, const ShapeSource& shapes,
                                                         std::span<const StreamText> texts, const ByteSink& sink,
                                                         const CancelToken& cancel);

/// write_gds_stream to `path` through `<path>.part`, renamed once complete;
/// the partial file is removed on failure or cancel (TAPEOUT-SEALRING-050).
[[nodiscard]] diag::Outcome<StreamSpan> write_gds_file(platform::FileSystem& fs, const platform::Path& path,
                                                       std::string_view structure, const ShapeSource& shapes,
                                                       std::span<const StreamText> texts, const CancelToken& cancel);

/// The vendor view of a stream written to `gds_file`: `magscale` ("1 10" for
/// gf180mcu, "1 2" for ihp-sg13g2), `timestamp` in seconds since the epoch,
/// FIXED_BBOX in internal units, no paint.
[[nodiscard]] std::string vendor_mag(std::string_view technology, std::string_view magscale, std::int64_t timestamp,
                                     const db::Rect& fixed_bbox, std::string_view gds_file, const StreamSpan& span);

}  // namespace hefesto::tapeout::sealring
