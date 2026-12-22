// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The pure parts of the sky130 tiled fill (design D6; tasks.md 5.1): the
// tile loop of generate_fill.py with its clamp, the origin warning, the
// micrometre text of the box commands, the output folder and the top cell's
// name. Ported from open_pdks @ c6df28c1
// sky130/custom/scripts/generate_fill.py (lines 180-376: the Tcl tile loop
// and the output folder rule); open_pdks is Apache-2.0
// (THIRD_PARTY_NOTICES.md).
//
// Owner: SKYFILL.

#include <algorithm>
#include <cstdio>
#include <string>

#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/sky130/tiled.hpp"

namespace hefesto::tapeout::fill {

unsigned fill_worker_count(unsigned threads, std::size_t tiles, unsigned hardware) noexcept {
  const unsigned asked = threads != 0 ? threads : hardware;
  const auto most = static_cast<unsigned>(std::min<std::size_t>(tiles, kMaxFillWorkers));
  return std::clamp(asked, 1U, std::max(1U, most));
}

std::uint64_t tile_axis_count(db::Coord width, db::Coord tile) noexcept {
  if (width <= 0 || tile < 1) {
    return 0;
  }
  const auto w = static_cast<std::uint64_t>(width);
  const auto t = static_cast<std::uint64_t>(tile);
  return (w + t - 1) / t;
}

std::vector<Tile> tile_grid(const db::Rect& extent, db::Coord tile, Clamp clamp) {
  const db::Coord width = extent.x1 - extent.x0;
  const db::Coord height = extent.y1 - extent.y0;
  const std::uint64_t xtiles = tile_axis_count(width, tile);
  const std::uint64_t ytiles = tile_axis_count(height, tile);
  // The reference compares the high edge with the width (Q-TAPEOUT-4).
  const db::Coord xlimit = clamp == Clamp::reference ? width : extent.x1;
  const db::Coord ylimit = clamp == Clamp::reference ? height : extent.y1;
  std::vector<Tile> out;
  const std::size_t count = xtiles * ytiles;  // no cast: std::uint64_t is std::size_t on LP64 Linux (-Wuseless-cast)
  out.reserve(count);
  for (std::uint64_t y = 0; y < ytiles; ++y) {
    for (std::uint64_t x = 0; x < xtiles; ++x) {
      const db::Coord xlo = extent.x0 + static_cast<db::Coord>(x) * tile;
      const db::Coord ylo = extent.y0 + static_cast<db::Coord>(y) * tile;
      const db::Rect full{xlo, ylo, xlo + tile, ylo + tile};
      const db::Rect comment{xlo, ylo, std::min(full.x1, xlimit), std::min(full.y1, ylimit)};
      out.push_back(Tile{static_cast<int>(x), static_cast<int>(y), comment, full});
    }
  }
  return out;
}

std::optional<diag::Diagnostic> origin_warning(const db::Rect& extent, Clamp clamp) {
  if (clamp != Clamp::reference || (extent.x0 == 0 && extent.y0 == 0)) {
    return std::nullopt;
  }
  return diag::make(codes::kOffOriginClamp,
                    "The layout's extent starts at (" + std::to_string(extent.x0) + ", " + std::to_string(extent.y0) +
                        "), not at the origin: the reference tile clamp compares tile edges with the extent's "
                        "width and height, so the last row and column of tiles are clipped as generate_fill.py "
                        "clips them (recipe option clamp = \"extent\" clamps to the extent).");
}

std::string um_text(Nm nm) {
  char text[32];
  std::snprintf(text, sizeof text, "%.3f", static_cast<double>(nm) / 1000.0);
  std::string out{text};
  while (!out.empty() && out.back() == '0') {
    out.pop_back();
  }
  if (!out.empty() && out.back() == '.') {
    out.pop_back();
  }
  return out + "um";
}

platform::Path output_folder(platform::FileSystem& fs, const platform::Path& layout) {
  const platform::Path dir = layout.parent_path();
  const platform::Path base = dir.empty() ? platform::Path{"."} : dir;
  if (fs.exists(base / "gds")) {
    return dir / "gds";
  }
  if (fs.exists(base / ".." / "gds")) {
    return (base / ".." / "gds").lexically_normal();
  }
  return dir;
}

std::string layout_stem(const platform::Path& layout) {
  const std::string name = layout.filename().string();
  return name.substr(0, name.find('.'));
}

}  // namespace hefesto::tapeout::fill
