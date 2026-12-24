// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The IHP sg13g2 seal ring generator (capability tapeout-seal-ring "IHP seal
// ring cells", "IHP seal ring assembly"; openspec/changes/
// m13-tapeout-sealring design.md D6, "Area contracts" IHP). Follows
// IHP-Open-PDK 5e6d592e ihp-sg13g2/libs.tech/magic/sealring_side.tcl,
// sealring_corner.tcl and generate_seal.py (Apache-2.0): the native cells
// are the scripts' paint steps (the corner from the generated, committed
// corner_table.inc), keyed to the scripts' SHA-256 digests (Q-TAPEOUT-36);
// the assembly is generate_seal.py's (Q-TAPEOUT-32) with a numeric square
// test (Q-TAPEOUT-34) and the square frame's height from u2i(H) (Q-TAPEOUT-33,
// fixed in both modes: the capture showed the open ring).
//
// Owner: IHP.

#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/sealring/recipe/gds_stream.hpp"
#include "hefesto/tapeout/sealring/recipe/recipe.hpp"
#include "hefesto/tapeout/sealring/sky130/sky130.hpp"

namespace hefesto::script {
class Interpreter;
}

namespace hefesto::tapeout::sealring::ihp {

using sky130::GenerationHost;
using sky130::PdkPaths;

/// One painted rectangle of a cell, in Magic internal units of ihp-sg13g2.
struct PaintedRect {
  std::string layer;
  db::Rect rect;
};

/// A native cell: name, rectangles in paint order, FIXED_BBOX.
struct CellSpec {
  std::string name;
  std::vector<PaintedRect> paint;
  db::Rect fixed_bbox;
};

/// The default side length of sealring_side.tcl.
inline constexpr db::Coord kDefaultSideLength = 21600;

/// `sealring_side<suffix>` of side length L (sealring_side.tcl). L must be
/// positive (TAPEOUT-SEALRING-003 otherwise).
[[nodiscard]] diag::Outcome<CellSpec> ihp_side_cell(db::Coord length, std::string_view suffix);
/// `sealring_corner` (sealring_corner.tcl, 219 rectangles).
[[nodiscard]] diag::Outcome<CellSpec> ihp_corner_cell();

/// The SHA-256 digests the native cells were checked against.
[[nodiscard]] std::string_view checked_side_digest() noexcept;
[[nodiscard]] std::string_view checked_corner_digest() noexcept;
/// True when the PDK's sealring_side.tcl and sealring_corner.tcl have the
/// checked SHA-256 digests (read through the D13 caps; a missing or
/// oversized script does not match).
[[nodiscard]] bool native_matches(platform::FileSystem& fs, const PdkPaths& pdk);

/// One instance of `sealring_complete`: generate_seal.py's `box position`
/// (the lower-left of the instance's bounding box), `getcell` rotation
/// (0, 90, 180 or 270) and `identify` name.
struct Placement {
  std::string instance;
  std::string cell;
  int rotation = 0;
  db::Coord x = 0, y = 0;
};

/// generate_seal.py's assembly for a validated request, in internal units.
struct Assembly {
  bool square = false;
  std::int64_t separation = 0;  // u2i(10.8 + 2E)
  std::int64_t iwidth = 0;      // u2i(W) + separation
  std::int64_t iheight = 0;     // u2i(H) + separation (Q-TAPEOUT-33)
  std::vector<CellSpec> sides;  // sealring_side, or _topbottom then _leftright
  std::vector<Placement> instances;  // the eight, in the reference's order
};

/// The square frame's height. The reference computes it from iwidth, which
/// already holds the separation (`fixed` = false: iwidth + separation); the
/// fix of Q-TAPEOUT-33 is u2i(H) + separation (`fixed` = true).
[[nodiscard]] std::int64_t square_height(bool fixed, std::int64_t iwidth, std::int64_t u2i_height,
                                         std::int64_t separation) noexcept;

/// Q-TAPEOUT-33's Verified outcome: the capture (TAPEOUT-SEAL-10) showed the
/// open, taller square ring, so the fix applies in both magic-compat modes.
inline constexpr bool kSquareHeightFixed = true;

/// The assembly of a validated request (sizes from W, H and E).
[[nodiscard]] diag::Outcome<Assembly> assemble(const RingRequest& request);

/// The top cell and the cell file names the generator writes, in order
/// (the side cells, sealring_corner, sealring_complete).
inline constexpr std::string_view kTop = "sealring_complete";
inline constexpr std::string_view kCorner = "sealring_corner";
[[nodiscard]] std::vector<platform::Path> output_files(const RingRequest& request);

/// The padframe's lower-left corner inside sealring_complete, in internal
/// units on both axes: the ring band (2140) plus half the separation, the
/// separation counting both sides (generate_seal.py) — the inner offset of
/// "Wrap chip for every recipe".
[[nodiscard]] std::int64_t padframe_offset(const RingRequest& request);

/// `sealring_complete` as generate_seal.py assembles it (Q-TAPEOUT-32..34):
/// checks every output first (TAPEOUT-SEALRING-020 unless `force`), builds
/// the cells in a private session on the PDK's ihp-sg13g2 technology and
/// writes their .mag files atomically (TAPEOUT-SEALRING-050). The native
/// cells need the checked script digests; otherwise TAPEOUT-SEALRING-011
/// (the Tcl fallback runs only with an `interpreter`, which round 2 does not
/// provide). A cancelled token writes nothing.
[[nodiscard]] diag::Outcome<GeneratedRing> generate_ihp(const RingRequest& request, const PdkPaths& pdk,
                                                        GenerationHost& host, script::Interpreter* interpreter,
                                                        const CancelToken& cancel);

// --- The PCell ring (task 6.4; Q-TAPEOUT-13 Verified: the KLayout `sealring` PCell differs from the
// Magic-cell assembly, so it is the default IHP ring and `-magic` selects the assembly) ---------------

/// The PCell ring's cell, as LibreLane's tech/scripts/sealring.py names it.
inline constexpr std::string_view kPcellTop = "sealring";
/// sg13g2_tech.json `sealring_complete_edgeBox`: EdgeSeal boundary to the ring, µm.
inline constexpr double kPcellEdgeBoxUm = 25.0;
/// The die around a padframe: the PCell's metal starts edgeBox + 3 + 4.2 =
/// 32.2 µm inside the die, and the Magic frame W puts its Metal1 box at W +
/// 17.8 µm, so die = W + 82.2 µm (+ 2·E with a separation E): the two rings'
/// metal coincide (TAPEOUT-SEAL-07 aligns them on 8/0).
inline constexpr db::Coord kPcellDieExtraNm = 82200;
/// The padframe's offset inside the PCell die: half of kPcellDieExtraNm.
inline constexpr db::Coord kPcellFrameOffsetNm = kPcellDieExtraNm / 2;
/// The straight metal's inner edge from the die edge (edgeBox + 3 + 4.2 + 4.2).
inline constexpr db::Coord kPcellBandNm = 36400;

/// Every shape of IHP's `sealring` PCell (sg13g2_pycell_lib/ihp/sealring_code.py,
/// IHP-Open-PDK 5e6d592e, Apache-2.0) for a die of `die_x_um` x `die_y_um`
/// with its defaults (no label, no slit), lower-left corner at (0, 0), in nm.
void pcell_shapes(double die_x_um, double die_y_um, const ShapeSink& sink);

/// The PCell's two text labels (TEXT 63/0): the registration size and area,
/// and the PDK version as the PCell writes it for a PDK that is not a git
/// checkout (ciel installs): "Unknown (Not a Git repo or Git not installed)".
[[nodiscard]] std::vector<StreamText> pcell_texts(double die_x_um, double die_y_um);

/// The PCell die of a validated request, nm: W + 82.2 µm + 2·E per side.
[[nodiscard]] std::array<db::Coord, 2> pcell_die_nm(const RingRequest& request);

/// The PCell ring's outputs: sealring.gds and its vendor view sealring.mag.
[[nodiscard]] std::array<platform::Path, 2> pcell_output_files(const RingRequest& request);

/// The default IHP ring: the PCell geometry as Hefesto's own GDS stream behind
/// a GDS-backed vendor view (as gf180mcu, Q-TAPEOUT-301), named `sealring`.
/// Needs no PDK script. TAPEOUT-SEALRING-020 without -force when an output
/// exists; a cancelled token writes nothing.
[[nodiscard]] diag::Outcome<GeneratedRing> generate_ihp_pcell(const RingRequest& request,
                                                              std::string_view technology, GenerationHost& host,
                                                              const CancelToken& cancel);

}  // namespace hefesto::tapeout::sealring::ihp
