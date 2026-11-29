// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The paint pass of the PostScript writer (capability plot-output
// "PostScript paint output"; design D8): a port of plotPSPaint with its
// rectangle merge buffer (plotPSFlushRect), line buffer (plotPSLine,
// plotPSFlushLine), line-width state and the boundary walk along each tile
// side, over the hierarchical tile enumeration of connect::search_tree_tiles
// (Magic's DBTreeSrTiles with the window's expansion state).
// (Magic ref: plot/plotPS.c:298-747)
//
// Owner: PS.

#include <algorithm>
#include <vector>

#include "plot/ps/writer.hpp"

namespace hefesto::plot::ps {

namespace {

// Magic's types seen across a side: TiGetTopType of a tile below,
// TiGetRightType of a tile to the left, TiGetBottomType of a tile above,
// TiGetLeftType of a tile to the right.
tech::TileType facing_type(const db::TileView& n, db::Side side) {
  if (!n.split) {
    return n.type;
  }
  const bool direction = n.diagonal == db::Diagonal::nw_se;  // TT_DIRECTION
  switch (side) {
    case db::Side::bottom:
      return direction ? n.right_type : n.left_type;
    case db::Side::left:
      return n.right_type;
    case db::Side::top:
      return direction ? n.left_type : n.right_type;
    case db::Side::right:
      return n.left_type;
  }
  return n.type;
}

// Whether a split tile's reported triangle has no edge on `side`
// (the goto searchleft / searchtop / searchright tests of plotPSPaint).
bool split_lacks_side(const db::TileView& t, db::Side side) {
  if (!t.split) {
    return false;
  }
  const bool right = t.right_side;                          // TT_SIDE
  const bool direction = t.diagonal == db::Diagonal::nw_se;  // SplitDirection
  switch (side) {
    case db::Side::bottom:
      return (!right) != direction;
    case db::Side::left:
      return right;
    case db::Side::top:
      return right != direction;
    case db::Side::right:
      return !right;
  }
  return false;
}

// Whether `side` of `area` lies on the plane's infinite boundary (TiPlaneRect).
bool at_plane_edge(const db::Rect& area, db::Side side) {
  switch (side) {
    case db::Side::bottom:
      return area.y0 <= db::kPlaneMin;
    case db::Side::left:
      return area.x0 <= db::kPlaneMin;
    case db::Side::top:
      return area.y1 >= db::kPlaneMax;
    case db::Side::right:
      return area.x1 >= db::kPlaneMax;
  }
  return true;
}

// The part of `side` of `tile` shared with neighbour `n` (in the tile's cell).
db::Rect shared_edge(const db::Rect& tile, const db::Rect& n, db::Side side) {
  if (side == db::Side::bottom || side == db::Side::top) {
    const db::Coord y = side == db::Side::bottom ? tile.y0 : tile.y1;
    return db::Rect{std::max(n.x0, tile.x0), y, std::min(n.x1, tile.x1), y};
  }
  const db::Coord x = side == db::Side::left ? tile.x0 : tile.x1;
  return db::Rect{x, std::max(n.y0, tile.y0), x, std::min(n.y1, tile.y1)};
}

}  // namespace

Writer::Writer(std::ostream& out, const Region& region, const Params& params, const PlotContext& context, int delta)
    : out_(out), region_(region), params_(params), magic_compat_(context.magic_compat), bbox_(region.area),
      delta_(delta) {}

void Writer::set_width(LineWidth width) {
  if (width_ == width) {
    return;
  }
  out_ << 'l' << static_cast<int>(width) << '\n';
  width_ = width;
}

void Writer::reset() {
  curxbot_ = curybot_ = curwidth_ = curheight_ = -2;
  curx1_ = curx2_ = cury1_ = cury2_ = -2;
}

void Writer::flush_rect(int fill) {
  if (curwidth_ <= 0) {
    return;
  }
  if (fill == kPsSolid) {
    out_ << curxbot_ << ' ' << curybot_ << ' ' << curwidth_ << ' ' << curheight_ << " ms\n";
  } else {
    out_ << curxbot_ << ' ' << curybot_ << ' ' << curxbot_ + curwidth_ << ' ' << curybot_ + curheight_ << " fb\n";
  }
}

void Writer::flush_line() {
  if (cury1_ == cury2_) {
    if (curx1_ != curx2_) {  // equal only when nothing is buffered
      out_ << curx2_ - curx1_ << ' ' << curx1_ << ' ' << cury1_ << " hl\n";
    }
  } else if (curx1_ == curx2_) {
    out_ << cury2_ - cury1_ << ' ' << curx1_ << ' ' << cury1_ << " vl\n";
  } else {
    out_ << curx1_ << ' ' << cury1_ << ' ' << curx2_ << ' ' << cury2_ << " ml\n";
  }
}

void Writer::line(db::Point p1, db::Point p2) {
  // Order by x, then clip against the vertical lines at the area's sides.
  if (p1.x > p2.x) {
    std::swap(p1, p2);
  }
  int x1 = p1.x - bbox_.x0;
  int x2 = p2.x - bbox_.x0;
  int y1 = p1.y - bbox_.y0;
  int y2 = p2.y - bbox_.y0;
  if (x1 > bbox_.x1 - bbox_.x0 || x2 < 0) {
    return;
  }
  if (y2 < y1) {
    swap_line_ends(x1, y1, x2, y2, magic_compat_);
  }
  if (y1 > bbox_.y1 - bbox_.y0 || y2 < 0) {
    return;
  }
  if (!merge_line(x1, y1, x2, y2)) {
    flush_line();
    curx1_ = x1;
    curx2_ = x2;
    cury1_ = y1;
    cury2_ = y2;
  }
}

bool Writer::merge_line(int x1, int y1, int x2, int y2) {
  // A vertical segment continuing the buffered one end to end.
  if (x1 == x2 && x1 == curx1_ && x2 == curx2_ && (y1 == cury2_ || y2 == cury1_)) {
    if (y1 == cury2_) {
      cury2_ = y2;
    } else {
      cury1_ = y1;
    }
    return true;
  }
  // Likewise horizontal.
  if (y1 == y2 && y1 == cury1_ && y2 == cury2_ && (x1 == curx2_ || x2 == curx1_)) {
    if (x1 == curx2_) {
      curx2_ = x2;
    } else {
      curx1_ = x1;
    }
    return true;
  }
  return false;
}

void Writer::emit_outline_rect(const db::Rect& root_rect, int fill) {
  const db::Rect& r = root_rect;
  if (magic_compat_) {
    // Magic writes a rectangle only when its lower-left corner is inside
    // the area (Q-MISC-41, compat ON).
    if (r.x0 < bbox_.x0 || r.x0 > bbox_.x1 || r.y0 < bbox_.y0 || r.y0 > bbox_.y1) {
      return;
    }
  } else if (r.x1 < bbox_.x0 || r.x0 > bbox_.x1 || r.y1 < bbox_.y0 || r.y0 > bbox_.y1) {
    return;  // OFF: any part touching the area is written; rectclip trims it
  }
  const char kind = fill == kPsCross ? 'x' : (fill == kPsSolid ? 's' : 'r');
  out_ << r.x0 - bbox_.x0 << ' ' << r.y0 - bbox_.y0 << ' ' << r.x1 - r.x0 << ' ' << r.y1 - r.y0 << " m" << kind
       << '\n';
}

void Writer::paint_style(const PsStyle& style) {
  out_ << "col" << style.color << '\n';
  if (style.stipple >= 0) {
    out_ << style.stipple << " sl\n";
  }
  style_ = &style;
  mask_ = region_.layers & style.types;
  if (!mask_.empty() && region_.root != nullptr) {
    connect::search_tree_tiles(*region_.root, bbox_, mask_, region_.expanded, magic_compat_,
                               [this](const connect::TreeTile& t) {
                                 paint_tile(t);
                                 return true;
                               });
  }
  flush_rect(style.stipple);
  flush_line();
  reset();
  style_ = nullptr;
}

void Writer::paint_tile(const connect::TreeTile& t) {
  const db::Rect root = db::apply(t.to_root, t.tile.area);
  if (style_->stipple == kPsCross || style_->stipple == kPsBorder) {
    // An outline with a cross (or just an outline); nothing else.
    set_width(LineWidth::medium);
    emit_outline_rect(root, style_->stipple);
    return;
  }
  if (t.tile.split) {
    paint_triangle(t, root);
  } else {
    paint_rect(root);
  }
  if (params_.ps_boundary) {
    boundaries(t);
  }
}

void Writer::paint_triangle(const connect::TreeTile& t, const db::Rect& root) {
  flush_rect(style_->stipple);
  flush_line();
  reset();
  const db::TriangleSide side = db::transform_triangle(t.to_root, t.tile.diagonal, t.tile.right_side);
  Polygon poly = clip_triangle(root, bbox_, side);
  for (int i = 0; i < poly.count; ++i) {
    db::Point& p = poly.points[static_cast<std::size_t>(i)];
    p.x -= bbox_.x0;
    p.y -= bbox_.y0;
    out_ << p.x << ' ' << p.y << ' ';
  }
  out_ << poly.count << " tb\n";
  if (!params_.ps_boundary) {
    return;
  }
  set_width(LineWidth::thin);
  for (int i = 0; i < poly.count; ++i) {  // the diagonal is always drawn
    const db::Point& a = poly.points[static_cast<std::size_t>(i)];
    const db::Point& b = poly.points[static_cast<std::size_t>((i + 1) % poly.count)];
    if (a.x != b.x && a.y != b.y) {
      out_ << a.x << ' ' << a.y << ' ' << b.x << ' ' << b.y << " ml\n";
      break;
    }
  }
}

void Writer::paint_rect(db::Rect root) {
  root.x0 = std::max(root.x0, bbox_.x0);  // GeoClip
  root.y0 = std::max(root.y0, bbox_.y0);
  root.x1 = std::min(root.x1, bbox_.x1);
  root.y1 = std::min(root.y1, bbox_.y1);
  const int xbot = root.x0 - bbox_.x0;
  const int width = root.x1 - root.x0;
  const int ybot = root.y0 - bbox_.y0;
  const int height = root.y1 - root.y0;
  if (width == curwidth_ && xbot == curxbot_ && (ybot == curybot_ + curheight_ || ybot + height == curybot_)) {
    const bool above = ybot == curybot_ + curheight_;
    curheight_ += height;
    if (!above) {
      curybot_ = ybot;
    }
  } else if (height == curheight_ && ybot == curybot_ && (xbot == curxbot_ + curwidth_ || xbot + width == curxbot_)) {
    const bool right = xbot == curxbot_ + curwidth_;
    curwidth_ += width;
    if (!right) {
      curxbot_ = xbot;
    }
  } else {
    flush_rect(style_->stipple);
    curheight_ = height;
    curwidth_ = width;
    curxbot_ = xbot;
    curybot_ = ybot;
  }
  if (params_.ps_boundary) {
    set_width(LineWidth::thin);
  }
}

void Writer::boundaries(const connect::TreeTile& t) {
  // Magic's order: bottom, left, top, right.
  for (const db::Side side : {db::Side::bottom, db::Side::left, db::Side::top, db::Side::right}) {
    if (!split_lacks_side(t.tile, side) && !at_plane_edge(t.tile.area, side)) {
      boundary_side(t, side);
    }
  }
}

void Writer::boundary_side(const connect::TreeTile& t, db::Side side) {
  const db::Rect& area = t.tile.area;
  const bool horizontal = side == db::Side::bottom || side == db::Side::top;
  std::vector<db::TileView> neighbours;
  t.def->plane(t.plane).neighbors(t.tile, side, horizontal ? area.x0 : area.y0, horizontal ? area.x1 : area.y1,
                                  neighbours);
  // Magic walks the top side right to left and the right side top to bottom.
  if (side == db::Side::top || side == db::Side::right) {
    std::reverse(neighbours.begin(), neighbours.end());
  }
  for (const db::TileView& n : neighbours) {
    if (mask_.test(facing_type(n, side))) {
      continue;
    }
    const db::Rect edge = db::apply(t.to_root, shared_edge(area, n.area, side));
    line(db::Point{edge.x0, edge.y0}, db::Point{edge.x1, edge.y1});
  }
}

void swap_line_ends(int& x1, int& y1, int& x2, int& y2, bool magic_compat) {
  if (magic_compat) {
    // plotPSLine swaps the ends through a float temporary, which rounds
    // coordinates beyond 2^24 to the float grid.
    float tmp = static_cast<float>(y2);
    y2 = y1;
    y1 = static_cast<int>(tmp);
    tmp = static_cast<float>(x2);
    x2 = x1;
    x1 = static_cast<int>(tmp);
    return;
  }
  std::swap(x1, x2);
  std::swap(y1, y2);
}

}  // namespace hefesto::plot::ps
