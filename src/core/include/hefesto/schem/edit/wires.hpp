// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Wire routing and junction dots of the wire tool (capability
// schematic-editing "Wires"). The tool computes the segments of a route
// and issues one `schematic wire` command per segment, so a replayed log
// draws the same wires.
//
// Owner: EDIT.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "hefesto/schem/file/document.hpp"

namespace hefesto::schem {

/// The route between the two points of a wire: horizontal then vertical,
/// vertical then horizontal, or one oblique segment.
enum class WireRoute : std::uint8_t { horizontal_first, vertical_first, oblique };

struct WireSegment {
  Point p1;
  Point p2;

  friend bool operator==(const WireSegment&, const WireSegment&) = default;
};

/// The segments of a wire from `from` to `to`: two for a Manhattan route
/// (one when the points share a coordinate), one for an oblique route, none
/// when the points are equal.
[[nodiscard]] std::vector<WireSegment> route_wire(Point from, Point to, WireRoute route);

/// The route after `route` in the cycle H-V, V-H, oblique.
[[nodiscard]] WireRoute next_route(WireRoute route) noexcept;

/// "Orthogonal routing": H-V when the pointer moved at least as far
/// horizontally as vertically from `from`, else V-H.
[[nodiscard]] WireRoute orthogonal_route(Point from, Point pointer) noexcept;

/// The junction dots of `document`: each wire endpoint where, counting
/// every other wire whose interior holds it as 2 and every other wire with
/// a coincident endpoint as 1, the count is greater than 1. Each point once,
/// in wire order.
[[nodiscard]] std::vector<Point> junction_points(const Document& document);

/// "Cut wire": splits wire `index` at `p`, which must lie in its interior.
/// The wire keeps its first point and ends at `p`; the second piece, with
/// the same attributes, is appended. Returns the index of the appended
/// piece; nullopt (nothing changed) when `p` is not in the interior.
std::optional<std::size_t> cut_wire(Document& document, std::size_t index, Point p);

/// "Break wires": splits each wire of `wires` at every point where the
/// endpoint of another wire or one of `pins` touches its interior. The
/// pieces after the first are appended. Returns the indices of all pieces
/// of the given wires (each given wire first), ascending.
std::vector<std::size_t> break_wires(Document& document, std::span<const std::size_t> wires,
                                     std::span<const Point> pins);

/// "Auto-trim": merges collinear wires that overlap, or touch end to end at
/// a point no other wire ends at (the earlier wire takes the union and keeps
/// its attributes, the later one is removed), then splits every wire at the
/// endpoints of other wires touching its interior (T junctions).
void trim_wires(Document& document);

}  // namespace hefesto::schem
