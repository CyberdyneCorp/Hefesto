// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The gf180mcu seal ring geometry, ported function by function from the
// pinned reference (Q-TAPEOUT-37; design D7): gf180mcu_fd_pr 5e4be872
// cells/klayout/pymacros/sealring_cells/draw_sealring.py (draw_sealring,
// draw_sealring_edge, draw_sealring_corner) and layers.py, Copyright 2025
// Leo Moser, Apache-2.0. sealring.py runs the PCell with its defaults:
// metal level Metal5 (the tables stop after Metal5 and Via4) and packaging
// "bonding".
//
// KLayout's arithmetic is kept: every length is a double in µm computed with
// the script's operations in its order, converted to the 1 nm database unit
// by rounding, and the via row count `(h - i * stagger) / (distance2 +
// size)` is truncated (KLayout takes the float as an unsigned count). The
// cell is flattened, so each edge, via and corner is one shape; only
// GUARD_RING_MK is merged (one polygon, written as KLayout writes a polygon
// with a hole: the hole joined to the hull along its top edge).
// Owner: GF.

#include <array>
#include <cmath>
#include <cstdint>
#include <functional>

#include "hefesto/tapeout/sealring/gf180/gf180.hpp"

namespace hefesto::tapeout::sealring::gf180 {

namespace {

constexpr double kDbu = 0.001;  // µm per database unit
constexpr double kEdge = kEdgeWidthUm;
// draw_sealring.py c2c_spacing, v2v_spacing.
constexpr double kC2c = 0.7;
constexpr double kV2v = 0.7;
// vias_edge_width["bonding"].
constexpr int kViasEdgeWidth = 16;

// layers.py (the layers the Metal5 "bonding" ring draws).
constexpr GdsLayer kPad{37, 0};
constexpr GdsLayer kComp{22, 0};
constexpr GdsLayer kPplus{31, 0};
constexpr GdsLayer kMetal1{34, 0};
constexpr GdsLayer kMetal2{36, 0};
constexpr GdsLayer kMetal3{42, 0};
constexpr GdsLayer kMetal4{46, 0};
constexpr GdsLayer kMetal5{81, 0};
constexpr GdsLayer kContact{33, 0};
constexpr GdsLayer kVia1{35, 0};
constexpr GdsLayer kVia2{38, 0};
constexpr GdsLayer kVia3{40, 0};
constexpr GdsLayer kVia4{41, 0};

struct Solid {
  GdsLayer layer;
  double start;
  double end;
};

// solid_layers_table["bonding"] up to Metal5 (the loop breaks at max_metal).
constexpr std::array<Solid, 9> kSolids = {{{kPad, 4, 13},
                                           {kComp, 0, 16},
                                           {kPplus, 0, 16},
                                           {kGuardRingMk, 0, 16},
                                           {kMetal1, 1, 16},
                                           {kMetal2, 0, 16},
                                           {kMetal3, 1, 16},
                                           {kMetal4, 0, 16},
                                           {kMetal5, 1, 16}}};

struct ViaRow {
  GdsLayer layer;
  double start;
  double size;
  double distance;
  double distance2;
  double stagger;
};

// contact_vias_table up to Via4 (the loop breaks at max_via); stagger is
// computed as the script writes it (size - 0.1).
const std::array<ViaRow, 5> kVias = {{{kContact, 3.7, 0.22, 1.6, kC2c, 0.22 - 0.1},
                                      {kVia1, 4.44, 0.26, 1.8, kV2v, 0.26 - 0.1},
                                      {kVia2, 3.0, 0.26, 1.8, kV2v, 0.26 - 0.1},
                                      {kVia3, 4.08, 0.26, 1.8, kV2v, 0.26 - 0.1},
                                      {kVia4, 3.36, 0.26, 1.8, kV2v, 0.26 - 0.1}}};

using Corner = std::array<db::Point, 6>;

constexpr db::Point um(int x, int y) {
  return db::Point{x * 1000, y * 1000};
}

// corner_polygons["bonding"] up to Metal5, in µm; the five-point polygons
// repeat their last point to fit the array (dropped when emitted).
constexpr Corner kFull = {um(0, 16), um(16, 16), um(16, 0), um(9, 0), um(0, 9), um(0, 9)};
constexpr Corner kChamfered = {um(0, 16), um(15, 16), um(16, 15), um(16, 0), um(9, 0), um(0, 9)};
constexpr Corner kPadCorner = {um(3, 16), um(12, 16), um(16, 12), um(16, 3), um(12, 3), um(3, 12)};

struct CornerShape {
  GdsLayer layer;
  const Corner* points;
  std::size_t count;
};

const std::array<CornerShape, 9> kCorners = {{{kPad, &kPadCorner, 6},
                                              {kComp, &kFull, 5},
                                              {kPplus, &kFull, 5},
                                              {kGuardRingMk, &kFull, 5},
                                              {kMetal1, &kChamfered, 6},
                                              {kMetal2, &kFull, 5},
                                              {kMetal3, &kChamfered, 6},
                                              {kMetal4, &kFull, 5},
                                              {kMetal5, &kChamfered, 6}}};

db::Coord dbu(double value_um) {
  return static_cast<db::Coord>(std::llround(value_um / kDbu));
}

// A placement of the edge cell: (x, y) of the edge's own coordinates (x
// across the 16 µm band, 0 at the inner side; y along the edge) to the die.
using Place = std::function<db::Point(db::Point)>;

void emit_box(const ShapeSink& sink, GdsLayer layer, db::Rect box, const Place& place) {
  const db::Point a = place({box.x0, box.y0});
  const db::Point b = place({box.x1, box.y1});
  const db::Coord x0 = std::min(a.x, b.x);
  const db::Coord x1 = std::max(a.x, b.x);
  const db::Coord y0 = std::min(a.y, b.y);
  const db::Coord y1 = std::max(a.y, b.y);
  const std::array<db::Point, 4> points = {db::Point{x0, y0}, db::Point{x1, y0}, db::Point{x1, y1},
                                           db::Point{x0, y1}};
  sink(layer, points);
}

// draw_sealring_edge: the solid layers (GUARD_RING_MK is left to the merged
// polygon), then each via table row's staggered columns.
void draw_edge(double length, const Place& place, const ShapeSink& sink) {
  for (const Solid& solid : kSolids) {
    if (solid.layer != kGuardRingMk) {
      emit_box(sink, solid.layer, db::Rect{dbu(solid.start), 0, dbu(solid.end), dbu(length)}, place);
    }
  }
  for (const ViaRow& via : kVias) {
    const db::Coord size = dbu(via.size);
    const db::Coord pitch = dbu(via.distance2 + via.size);
    const auto columns = static_cast<int>((kViasEdgeWidth - via.start - via.size) / (via.size + via.distance)) + 1;
    for (int i = 0; i < columns; ++i) {
      const db::Coord x = dbu(via.start + (i * via.distance));
      const db::Coord y = dbu(i * via.stagger);
      const std::int64_t rows = via_rows(length, i, via.stagger, via.distance2 + via.size);
      for (std::int64_t j = 0; j < rows; ++j) {
        const auto y0 = static_cast<db::Coord>(y + (j * pitch));
        emit_box(sink, via.layer, db::Rect{x, y0, x + size, y0 + size}, place);
      }
    }
  }
}

// draw_sealring_corner, placed with one of the four corner transforms.
void draw_corners(const std::array<Place, 4>& places, const ShapeSink& sink) {
  for (const CornerShape& shape : kCorners) {
    if (shape.layer == kGuardRingMk) {
      continue;
    }
    for (const Place& place : places) {
      std::array<db::Point, 6> points{};
      for (std::size_t k = 0; k < shape.count; ++k) {
        points[k] = place((*shape.points)[k]);
      }
      sink(shape.layer, std::span<const db::Point>{points.data(), shape.count});
    }
  }
}

// GUARD_RING_MK of every edge and corner, merged: the chamfered outline with
// the inner rectangle as a hole, joined along the hole's top edge as the
// reference's GDS holds it.
void draw_guard_ring(db::Coord w, db::Coord h, const ShapeSink& sink) {
  constexpr db::Coord e = kEdgeWidthUm * 1000;
  constexpr db::Coord c = 9000;  // the corners' "16 - 7" chamfer
  const std::array<db::Point, 14> points = {
      db::Point{c, 0},         db::Point{0, c},         db::Point{0, h - e},     db::Point{e, h - e},
      db::Point{e, e},         db::Point{w - e, e},     db::Point{w - e, h - e}, db::Point{0, h - e},
      db::Point{0, h - c},     db::Point{c, h},         db::Point{w - c, h},     db::Point{w, h - c},
      db::Point{w, c},         db::Point{w - c, 0}};
  sink(kGuardRingMk, points);
}

}  // namespace

std::int64_t via_rows(double edge_length_um, int column, double stagger_um, double pitch_um) {
  const double rows = (edge_length_um - (column * stagger_um)) / pitch_um;
  return rows > 0 ? static_cast<std::int64_t>(rows) : 0;
}

void ring_shapes(double width_um, double height_um, const ShapeSink& sink) {
  const db::Coord e = dbu(kEdge);
  const db::Coord w = dbu(width_um);
  const db::Coord h = dbu(height_um);
  const db::Coord right = dbu(width_um - kEdge);
  const db::Coord top = dbu(height_um - kEdge);
  // draw_sealring: the vertical edge at M90 (16, 16) and R0 (w - 16, 16);
  // the horizontal one at R90 (w - 16, h - 16) and R270 (16, 16).
  const double vertical = height_um - (2 * kEdge);
  const double horizontal = width_um - (2 * kEdge);
  draw_edge(vertical, [e](db::Point p) { return db::Point{e - p.x, e + p.y}; }, sink);
  draw_edge(vertical, [e, right](db::Point p) { return db::Point{right + p.x, e + p.y}; }, sink);
  draw_edge(horizontal, [right, top](db::Point p) { return db::Point{right - p.y, top + p.x}; }, sink);
  draw_edge(horizontal, [e](db::Point p) { return db::Point{e + p.y, e - p.x}; }, sink);
  // The corner at R0 (0, 0), R270 (0, h), R180 (w, h) and R90 (w, 0).
  draw_corners({[](db::Point p) { return p; }, [h](db::Point p) { return db::Point{p.y, h - p.x}; },
                [w, h](db::Point p) { return db::Point{w - p.x, h - p.y}; },
                [w](db::Point p) { return db::Point{w - p.y, p.x}; }},
               sink);
  draw_guard_ring(w, h, sink);
}

}  // namespace hefesto::tapeout::sealring::gf180
