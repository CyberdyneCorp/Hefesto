// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The native gf180mcu seal ring generator (capability tapeout-seal-ring
// "Native gf180mcu seal ring"; openspec/changes/m13-tapeout-sealring
// design.md D7, "Area contracts" GF).
//
// A port of the pinned reference (Q-TAPEOUT-37): gf180mcu_fd_pr 5e4be872
// cells/klayout/scripts/sealring.py and pymacros/sealring_cells
// (draw_sealring.py, layers.py, sealring.py), Copyright 2025 LibreLane
// Contributors and Leo Moser, Apache-2.0 (see THIRD_PARTY_NOTICES.md). The
// script runs the `sealring` PCell with its defaults (metal level Metal5,
// packaging "bonding"): a 16 µm band at the die edge, flattened, with
// GUARD_RING_MK (167/5) merged into one polygon.
//
// The gf180mcuD Magic technology has no layer for 167/5 (its cifinput
// ignores it, Q-TAPEOUT-198) and the corners are 45-degree polygons, so the
// ring is written as Hefesto's own GDS (`sealring.gds`, 1 nm database unit)
// behind a GDS-backed vendor view (`sealring.mag`: FIXED_BBOX, GDS_FILE,
// GDS_START, GDS_END), which `gds write` copies verbatim (design D7).
//
// Owner: GF.

#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>

#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/sealring/recipe/recipe.hpp"
#include "hefesto/tapeout/sealring/sky130/sky130.hpp"

namespace hefesto::tech {
class Technology;
}

namespace hefesto::tapeout::sealring::gf180 {

/// The reference's cell name (sealring.py renames the static copy).
inline constexpr std::string_view kTop = "sealring";
/// draw_sealring.py `sealring_edge_width`: the drawn band, µm.
inline constexpr int kEdgeWidthUm = 16;
/// sealring.py `minimum_width`/`minimum_height` (3 x the band), µm.
inline constexpr int kMinimumSideUm = 3 * kEdgeWidthUm;

/// A GDS layer and datatype.
struct GdsLayer {
  std::int16_t layer = 0;
  std::int16_t datatype = 0;

  friend constexpr bool operator==(const GdsLayer&, const GdsLayer&) = default;
};

inline constexpr GdsLayer kGuardRingMk{167, 5};

/// Receives each shape of the ring in nm (a polygon's points without the
/// closing repeat; a rectangle as its four corners counterclockwise from
/// the lower left).
using ShapeSink = std::function<void(GdsLayer, std::span<const db::Point>)>;

/// Every shape of the flattened reference ring for a die of `width_um` x
/// `height_um` (as the script's --die-width/--die-height floats), lower
/// left corner at (0, 0). The order is the port's, not KLayout's.
void ring_shapes(double width_um, double height_um, const ShapeSink& sink);

/// The number of via rows of one via column of an edge (the PCell's
/// `(h - i * stagger) / (distance2 + size)`, truncated as KLayout takes it):
/// exposed for the unit tests.
[[nodiscard]] std::int64_t via_rows(double edge_length_um, int column, double stagger_um, double pitch_um);

/// The GDS_START/GDS_END offsets of the ring's structure body (after its
/// STRNAME record, through ENDSTR) in the stream.
struct StreamSpan {
  std::int64_t start = 0;
  std::int64_t end = 0;
};

/// Receives the GDS stream in order, in chunks of at most 1 MiB, so a ring
/// at the 50 000 µm side limit never sits whole in memory (D16 peak memory).
using ByteSink = std::function<diag::Status(std::string_view)>;

/// The ring as a GDS stream: library `sealring`, one structure `sealring`
/// holding every shape, database unit 1 nm, dates 1970-01-01 (the
/// comparators mask them). Stops at the first sink failure or when
/// `cancel` is requested (UI-INTERRUPT-001).
[[nodiscard]] diag::Outcome<StreamSpan> write_ring_gds(double width_um, double height_um, const ByteSink& sink,
                                                       const CancelToken& cancel);

/// The vendor view `sealring.mag` of a ring whose stream is `gds_file`,
/// stamped `timestamp` (seconds since the epoch).
[[nodiscard]] std::string ring_mag(std::string_view technology, std::int64_t timestamp, db::Coord width_nm, db::Coord height_nm,
                                   std::string_view gds_file, const StreamSpan& span);

/// The two output files of a request's folder: sealring.gds, sealring.mag.
[[nodiscard]] std::array<platform::Path, 2> output_files(const RingRequest& request);

/// The die of a validated request in nm: the size itself with `-outer`,
/// else the user area plus the recipe ring width on each side.
[[nodiscard]] std::array<db::Coord, 2> die_nm(const RingRequest& request, db::Coord ring_per_side_nm);

/// The ring for a validated request, on the gf180mcu layers including
/// GUARD_RING_MK 167/5; writes `sealring.gds` and `sealring.mag` to the
/// request's folder (TAPEOUT-SEALRING-020 without -force when either exists).
[[nodiscard]] diag::Outcome<GeneratedRing> generate_gf180(const RingRequest& request,
                                                          const tech::Technology& technology,
                                                          sky130::GenerationHost& host, const CancelToken& cancel);

}  // namespace hefesto::tapeout::sealring::gf180
