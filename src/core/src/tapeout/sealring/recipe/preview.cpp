// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The preview geometry of a validated request (design D4, D10; "Seal Ring
// dialog" "Preview follows the size"), from the recipes' formulas only:
// nothing is read or written, and a cancelled token stops it (Q-TAPEOUT-41).
// All rectangles in nm, the ring's lower-left outer corner at (0, 0).
// Owner: RECIPE.

#include <cstdint>

#include "hefesto/tapeout/sealring/recipe/recipe.hpp"
#include "hefesto/tapeout/sealring/sky130/sky130.hpp"
#include "tapeout/sealring/recipe/geometry.hpp"

namespace hefesto::tapeout::sealring {

namespace {

db::Coord nm(std::int64_t value) {
  return static_cast<db::Coord>(value);
}

// The four corner squares of side `corner` inside `outer`.
std::vector<db::Rect> corners(const db::Rect& outer, db::Coord corner) {
  return {db::Rect{outer.x0, outer.y0, outer.x0 + corner, outer.y0 + corner},
          db::Rect{outer.x1 - corner, outer.y0, outer.x1, outer.y0 + corner},
          db::Rect{outer.x0, outer.y1 - corner, outer.x0 + corner, outer.y1},
          db::Rect{outer.x1 - corner, outer.y1 - corner, outer.x1, outer.y1}};
}

db::Rect inset(const db::Rect& outer, db::Coord band) {
  return db::Rect{outer.x0 + band, outer.y0 + band, outer.x1 - band, outer.y1 - band};
}

// sky130: the mirrored quadrants span 0..dwidth (magscale 1 2, 5 nm units);
// the band is 6 µm, the slots repeat every 25 µm.
RingGeometry sky130_geometry(const RingRequest& request) {
  const sky130::Sky130Dims dims =
      sky130::sky130_dims(request.width.to_double(), request.height.to_double(), request.outer);
  RingGeometry g;
  g.outer = db::Rect{0, 0, nm(dims.dwidth * 5), nm(dims.dheight * 5)};
  g.inner = inset(g.outer, 6000);
  g.preview_outline = corners(g.outer, nm(kSky130CornerUnits * 5));
  g.slot_pitch_nm = nm(kSky130SlotPitchNm);
  return g;
}

// ihp-sg13g2: the generate_seal.py assembly (see geometry.hpp).
RingGeometry ihp_geometry(const RingRequest& request) {
  const std::int64_t iwidth = ihp_inner_units(request.width, request.separation);
  const std::int64_t iheight = ihp_inner_units(request.height, request.separation);
  RingGeometry g;
  g.outer = db::Rect{0, 0, nm((iwidth + kIhpOuterExtra) * 5), nm((iheight + kIhpOuterExtra) * 5)};
  g.inner = inset(g.outer, nm(kIhpBand * 5));
  g.preview_outline = corners(g.outer, nm(kIhpCornerSpan * 5));
  return g;
}

// gf180mcu: the ring width on each side of the user area.
RingGeometry gf180_geometry(const Recipe& recipe, const RingRequest& request) {
  const db::Coord band = recipe.ring_per_side_nm;
  const auto side = [&](const Decimal& d) { return nm(outer_side(recipe, request, d).micro / 1000); };
  RingGeometry g;
  g.outer = db::Rect{0, 0, side(request.width), side(request.height)};
  g.inner = inset(g.outer, band);
  g.preview_outline = corners(g.outer, band);
  return g;
}

}  // namespace

diag::Outcome<RingGeometry> preview(const Recipe& recipe, const RingRequest& request, const CancelToken& cancel) {
  if (cancel.requested()) {
    return cancelled();
  }
  switch (recipe.kind) {
    case Kind::sky130_quadrant:
      return sky130_geometry(request);
    case Kind::ihp_side_corner:
      return ihp_geometry(request);
    case Kind::native_gf180:
      return gf180_geometry(recipe, request);
  }
  return cancelled();
}

}  // namespace hefesto::tapeout::sealring
