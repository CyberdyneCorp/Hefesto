// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// A port of Magic's GrClipTriangle with clipping on: the triangle of a split
// tile clipped to the plotted area, as the 0- to 5-point polygon PlotPS
// writes before `tb`. The point order, the rounding of the clipped
// coordinates (xround, yround: half up on the 64-bit products) and the
// four corner cases are Magic's; the switch is split into one function per
// corner.
// (Magic ref: graphics/grClip.c:1155-1395)
//
// Owner: PS.

#include <cstdint>

#include "plot/ps/writer.hpp"

namespace hefesto::plot::ps {

namespace {

using dlong = std::int64_t;

/// The triangle being clipped: its points, the clip rectangle and the
/// bounding box's width and height (the xround / yround divisors).
struct Clip {
  Polygon& poly;
  const db::Rect& r;
  const db::Rect& c;
  dlong width;
  dlong height;

  db::Point& p(int i) { return poly.points[static_cast<std::size_t>(i)]; }

  [[nodiscard]] int xround(dlong d) const {
    return static_cast<int>((((d % height) << 1) >= height ? 1 : 0) + d / height);
  }
  [[nodiscard]] int yround(dlong d) const {
    return static_cast<int>((((d % width) << 1) >= width ? 1 : 0) + d / width);
  }
};

// TT_DIAGONAL: the upper-left (nw) triangle.
void clip_nw(Clip& k) {
  if (k.c.y1 < k.r.y1) {  // clip top
    const dlong delx = dlong{k.p(1).y - k.c.y1} * k.width;
    k.p(1).y = k.c.y1;
    k.p(0).y = k.c.y1;
    k.p(0).x -= k.xround(delx);
  }
  if (k.c.x0 > k.r.x0) {  // clip left
    const dlong dely = dlong{k.c.x0 - k.p(2).x} * k.height;
    k.p(1).x = k.c.x0;
    k.p(2).x = k.c.x0;
    k.p(2).y += k.yround(dely);
  }
  if (k.c.y0 > k.p(2).y) {  // clip bottom
    const dlong delx = dlong{k.c.y0 - k.p(2).y} * k.width;
    k.p(2).y = k.c.y0;
    k.p(3).y = k.c.y0;
    k.p(3).x = k.p(2).x + k.xround(delx);
    k.poly.count = 4;
    if (k.c.x1 < k.p(3).x) {  // clip right, rectangle
      k.p(3).x = k.c.x1;
      k.p(0).x = k.c.x1;
    } else if (k.c.x1 < k.p(0).x) {  // clip right, pentagon
      const dlong dely = dlong{k.p(0).x - k.c.x1} * k.height;
      k.p(0).x = k.c.x1;
      k.p(4).x = k.c.x1;
      k.p(4).y = k.p(0).y - k.yround(dely);
      k.poly.count = 5;
    }
  } else if (k.c.x1 < k.p(0).x) {  // clip right, quadrangle
    const dlong dely = dlong{k.p(0).x - k.c.x1} * k.height;
    k.p(0).x = k.c.x1;
    k.p(3).x = k.c.x1;
    k.p(3).y = k.p(0).y - k.yround(dely);
    k.poly.count = 4;
  }
  if (k.p(1).x > k.p(0).x || k.p(2).y > k.p(1).y) {
    k.poly.count = 0;  // clipped out of existence
  }
}

// TT_DIAGONAL | TT_DIRECTION: the lower-left (sw) triangle.
void clip_sw(Clip& k) {
  if (k.c.x0 > k.r.x0) {  // clip left
    const dlong dely = dlong{k.c.x0 - k.p(1).x} * k.height;
    k.p(1).x = k.c.x0;
    k.p(0).x = k.c.x0;
    k.p(0).y -= k.yround(dely);
  }
  if (k.c.y0 > k.r.y0) {  // clip bottom
    const dlong delx = dlong{k.c.y0 - k.p(2).y} * k.width;
    k.p(1).y = k.c.y0;
    k.p(2).y = k.c.y0;
    k.p(2).x -= k.xround(delx);
  }
  if (k.c.x1 < k.p(2).x) {  // clip right
    const dlong dely = dlong{k.p(2).x - k.c.x1} * k.height;
    k.p(2).x = k.c.x1;
    k.p(3).x = k.c.x1;
    k.p(3).y = k.p(1).y + k.yround(dely);
    k.poly.count = 4;
    if (k.c.y1 < k.p(3).y) {  // clip top, rectangle
      k.p(3).y = k.c.y1;
      k.p(0).y = k.c.y1;
    } else if (k.c.y1 < k.p(0).y) {  // clip top, pentagon
      const dlong delx = dlong{k.p(0).y - k.c.y1} * k.width;
      k.p(0).y = k.c.y1;
      k.p(4).y = k.c.y1;
      k.p(4).x = k.p(0).x + k.xround(delx);
      k.poly.count = 5;
    }
  } else if (k.c.y1 < k.p(0).y) {  // clip top, quadrangle
    const dlong delx = dlong{k.p(0).y - k.c.y1} * k.width;
    k.p(0).y = k.c.y1;
    k.p(3).y = k.c.y1;
    k.p(3).x = k.p(0).x + k.xround(delx);
    k.poly.count = 4;
  }
  if (k.p(1).y > k.p(0).y || k.p(2).x < k.p(1).x) {
    k.poly.count = 0;
  }
}

// TT_DIAGONAL | TT_SIDE: the lower-right (se) triangle.
void clip_se(Clip& k) {
  if (k.c.y0 > k.r.y0) {  // clip bottom
    const dlong delx = dlong{k.c.y0 - k.p(1).y} * k.width;
    k.p(1).y = k.c.y0;
    k.p(0).y = k.c.y0;
    k.p(0).x += k.xround(delx);
  }
  if (k.c.x1 < k.r.x1) {  // clip right
    const dlong dely = dlong{k.p(2).x - k.c.x1} * k.height;
    k.p(1).x = k.c.x1;
    k.p(2).x = k.c.x1;
    k.p(2).y -= k.yround(dely);
  }
  if (k.c.y1 < k.p(2).y) {  // clip top
    const dlong delx = dlong{k.p(2).y - k.c.y1} * k.width;
    k.p(2).y = k.c.y1;
    k.p(3).y = k.c.y1;
    k.p(3).x = k.p(2).x - k.xround(delx);
    k.poly.count = 4;
    if (k.c.x0 > k.p(3).x) {  // clip left, rectangle
      k.p(3).x = k.c.x0;
      k.p(0).x = k.c.x0;
    } else if (k.c.x0 > k.p(0).x) {  // clip left, pentagon
      const dlong dely = dlong{k.c.x0 - k.p(0).x} * k.height;
      k.p(0).x = k.c.x0;
      k.p(4).x = k.c.x0;
      k.p(4).y = k.p(0).y + k.yround(dely);
      k.poly.count = 5;
    }
  } else if (k.c.x0 > k.p(0).x) {  // clip left, triangle
    const dlong dely = dlong{k.c.x0 - k.p(0).x} * k.height;
    k.p(0).x = k.c.x0;
    k.p(3).x = k.c.x0;
    k.p(3).y = k.p(0).y + k.yround(dely);
    k.poly.count = 4;
  }
  if (k.p(0).x > k.p(1).x || k.p(1).y > k.p(2).y) {
    k.poly.count = 0;
  }
}

// TT_DIAGONAL | TT_SIDE | TT_DIRECTION: the upper-right (ne) triangle.
void clip_ne(Clip& k) {
  if (k.c.x1 < k.r.x1) {  // clip right
    const dlong dely = dlong{k.p(1).x - k.c.x1} * k.height;
    k.p(1).x = k.c.x1;
    k.p(0).x = k.c.x1;
    k.p(0).y += k.yround(dely);
  }
  if (k.c.y1 < k.r.y1) {  // clip top
    const dlong delx = dlong{k.p(2).y - k.c.y1} * k.width;
    k.p(1).y = k.c.y1;
    k.p(2).y = k.c.y1;
    k.p(2).x += k.xround(delx);
  }
  if (k.c.x0 > k.p(2).x) {  // clip left
    const dlong dely = dlong{k.c.x0 - k.p(2).x} * k.height;
    k.p(2).x = k.c.x0;
    k.p(3).x = k.c.x0;
    k.p(3).y = k.p(2).y - k.yround(dely);
    k.poly.count = 4;
    if (k.c.y0 >= k.p(3).y) {  // clip bottom, rectangle
      k.p(3).y = k.c.y0;
      k.p(0).y = k.c.y0;
    } else if (k.c.y0 > k.p(0).y) {  // clip bottom, pentagon
      const dlong delx = dlong{k.c.y0 - k.p(0).y} * k.width;
      k.p(0).y = k.c.y0;
      k.p(4).y = k.c.y0;
      k.p(4).x = k.p(0).x - k.xround(delx);
      k.poly.count = 5;
    }
  } else if (k.c.y0 > k.p(0).y) {  // clip bottom, quadrangle
    const dlong delx = dlong{k.c.y0 - k.p(0).y} * k.width;
    k.p(0).y = k.c.y0;
    k.p(3).y = k.c.y0;
    k.p(3).x = k.p(0).x - k.xround(delx);
    k.poly.count = 4;
  }
  if (k.p(1).y < k.p(0).y || k.p(2).x > k.p(1).x) {
    k.poly.count = 0;
  }
}

}  // namespace

Polygon clip_triangle(const db::Rect& r, const db::Rect& clip, const db::TriangleSide& side) {
  Polygon poly;
  auto& p = poly.points;
  const bool right = side.right_side;                          // TT_SIDE
  const bool direction = side.diagonal == db::Diagonal::nw_se;  // TT_DIRECTION
  if (!right) {
    p[1].x = r.x0;
    p[0].y = r.y1;
    p[2].y = r.y0;
    p[0].x = p[2].x = r.x1;
  } else {
    p[1].x = r.x1;
    p[0].y = r.y0;
    p[2].y = r.y1;
    p[0].x = p[2].x = r.x0;
  }
  if (!direction) {
    p[1].y = p[0].y;
    p[2].x = p[1].x;
  } else {
    p[0].x = p[1].x;
    p[1].y = p[2].y;
  }
  poly.count = 3;
  const dlong width = dlong{r.x1} - r.x0;
  const dlong height = dlong{r.y1} - r.y0;
  if (width <= 0 || height <= 0) {
    return poly;  // no split tile is this thin; the divisions below need both
  }
  Clip k{poly, r, clip, width, height};
  if (!right) {
    direction ? clip_sw(k) : clip_nw(k);
  } else {
    direction ? clip_ne(k) : clip_se(k);
  }
  return poly;
}

}  // namespace hefesto::plot::ps
