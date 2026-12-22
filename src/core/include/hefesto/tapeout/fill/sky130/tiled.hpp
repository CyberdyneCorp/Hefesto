// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// sky130 tiled fill (capability tapeout-fill-and-density "sky130 tiled fill
// generation", "sky130 wafflefill style semantics"; design D6 and "Area
// contracts" SKYFILL). generate_tiled() runs the steps of open_pdks
// generate_fill.py (GDS input) and generate_fill_mag.py (`.mag` input) in
// private sessions with their own technology (the recipe's `<variant>-
// GDS.tech`, or the session's technology for `.mag`), one per worker; the
// tile streams go to a TileStore and the assembly writes
// `<top>_fill_pattern.gds.gz` (round 3).
//
// Owner: SKYFILL.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/fill/api.hpp"

namespace hefesto::tapeout::fill {

/// One tile of the reference loop: its indices, the COMMENT box
/// (xlo, ylo, xhi, yhi after the clamp) and the unclipped FIXED_BBOX.
struct Tile {
  int x = 0;
  int y = 0;
  db::Rect comment;
  db::Rect fixed_bbox;
  friend bool operator==(const Tile&, const Tile&) = default;
};

/// The number of tiles per axis of `extent` for tile size `tile`: the
/// script's int(ceil(width / step)); 0 for an empty extent or a tile size
/// below 1. Pure.
[[nodiscard]] std::uint64_t tile_axis_count(db::Coord width, db::Coord tile) noexcept;

/// The most private sessions one tiled run starts: each holds the whole
/// layout (Q-TAPEOUT-316).
inline constexpr unsigned kMaxFillWorkers = 8;

/// The worker sessions of a run of `tiles` tiles asked for `threads`
/// (0 = `hardware`, the hardware concurrency): at least 1, at most
/// kMaxFillWorkers and at most the tile count. Pure.
[[nodiscard]] unsigned fill_worker_count(unsigned threads, std::size_t tiles, unsigned hardware) noexcept;

/// The tiles of `extent` in the reference order (y outer, x inner). With
/// Clamp::reference the high edge is clamped to the extent's width and
/// height (an absolute coordinate compared with a width, Q-TAPEOUT-4), with
/// Clamp::extent to its high corner. A clamped edge below its low edge is
/// kept as the reference computes it. Pure.
[[nodiscard]] std::vector<Tile> tile_grid(const db::Rect& extent, db::Coord tile, Clamp clamp);

/// TAPEOUT-FILLGEN-004 when `clamp` is the reference clamp and the extent
/// does not start at the origin. Pure.
[[nodiscard]] std::optional<diag::Diagnostic> origin_warning(const db::Rect& extent, Clamp clamp);

/// `<value>um` for a length in nanometres, as the reference writes 700um
/// and 1.6um (shortest decimal, no trailing zeros). Pure.
[[nodiscard]] std::string um_text(Nm nm);

/// Remaps the LAYER/DATATYPE pair of every element of a GDS stream through
/// `table` in place (gds_layers = "x28", Q-TAPEOUT-9); pairs not in the
/// table are kept. Returns the number of elements remapped. Pure.
std::uint64_t remap_gds_layers(std::string& stream, const std::vector<GdsRemap>& table);

/// Removes from a GDS stream every BOUNDARY, PATH and BOX element whose
/// bounding box overlaps one of `rects_nm` (nanometres; the stream's UNITS
/// record gives its database unit): the obstructions of every fill layer
/// ("no fill over" uses, the seal ring band, reserved regions; spec "Fill
/// blockage and protected regions"). Returns the number removed. Pure.
std::uint64_t drop_obstructed(std::string& stream, const std::vector<db::Rect>& rects_nm);

/// One structure of a GDS stream: its name and the copy span of a
/// read-only abstract (from after its STRNAME record to after its ENDSTR).
struct StructureSpan {
  std::string name;
  std::uint64_t start = 0;
  std::uint64_t end = 0;
  friend bool operator==(const StructureSpan&, const StructureSpan&) = default;
};

/// The structures of an uncompressed GDS stream in stream order. Pure.
[[nodiscard]] std::vector<StructureSpan> structure_spans(std::string_view stream);

/// The output folder of the reference: `gds/` beside the layout if it
/// exists, else `../gds/`, else the layout's folder.
[[nodiscard]] platform::Path output_folder(platform::FileSystem& fs, const platform::Path& layout);

/// The top cell the reference fills for `layout`: the file name up to its
/// first dot (`chip.gds.gz` is `chip`).
[[nodiscard]] std::string layout_stem(const platform::Path& layout);

/// The magic-tiled-style flow (generate_fill.py, generate_fill_mag.py).
[[nodiscard]] diag::Outcome<FillResult> generate_tiled(const FillRequest& request);

}  // namespace hefesto::tapeout::fill
