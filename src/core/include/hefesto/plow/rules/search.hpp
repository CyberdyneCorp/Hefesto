// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The plowing search primitives (capability plow, "Shadow search and
// atomize primitives", "Outline tracing primitive"; openspec/changes/
// m12-plowing design D8): the forward, initial and backward shadow
// searches, atomizing, and outline tracing, over one working plane. Each
// is a free function taking a visitor, as Magic's plowSrShadow,
// plowSrShadowInitial, plowSrShadowBack, plowAtomize and plowSrOutline
// take a client procedure; a visitor returning true stops the search.
//
// Hefesto walks the shadow searches with an explicit stack instead of
// Magic's recursion (plowShadowRHS, plowShadowLHS), so a long run of
// transparent tiles cannot exhaust the call stack; the order of the
// reported edges is Magic's. A walk that would leave the plane stops.
//
// Ported from Magic VLSI 8.3.694 plow/PlowSearch.c:60-1317, Copyright (C)
// 1985, 1990 Regents of the University of California (see
// THIRD_PARTY_NOTICES.md).
//
// Owner: ENGINE (openspec/changes/m12-plowing design D3).

#pragma once

#include <cstdint>

#include "hefesto/db/geometry.hpp"
#include "hefesto/plow/plane/tiles.hpp"
#include "hefesto/plow/plane/working_planes.hpp"
#include "hefesto/plow/queue/edge_queue.hpp"
#include "hefesto/tech/types.hpp"
#include "hefesto/util/function_ref.hpp"

namespace hefesto::plow {

/// An edge found by a search: x, ybot, ytop, the plane and both types are
/// fixed; newx is the trail of the edge's right-hand tile (shadow) or the
/// atomized target. Returning true stops the search.
using EdgeVisitor = util::FunctionRef<bool(const Edge&)>;

/// plowSrShadow: the first edge, at each y of `area`, whose right-hand
/// type is not in `ok`, seen from area.x0 (only edges with
/// area.x0 < x < area.x1). Returns true when the visitor stopped it.
bool shadow(WorkingPlanes& planes, tech::PlaneId plane, const db::Rect& area, const tech::TypeMask& ok,
            EdgeVisitor visit);

/// plowSrShadowInitial: as shadow(), but an edge is reported when its two
/// types differ and either is not in `ok`. As in Magic, only the tiles at
/// area.x0 use that test; the walk beyond a transparent tile uses
/// shadow()'s.
bool shadow_initial(WorkingPlanes& planes, tech::PlaneId plane, const db::Rect& area, const tech::TypeMask& ok,
                    EdgeVisitor visit);

/// plowSrShadowBack: the mirror of shadow(), from area.x1 - 1 leftward,
/// bottom to top, reporting the first edge whose left-hand type is not in
/// `ok` (newx: the trail of the right-hand tile).
bool shadow_back(WorkingPlanes& planes, tech::PlaneId plane, const db::Rect& area, const tech::TypeMask& ok,
                 EdgeVisitor visit);

/// plowAtomize: for each tile R whose left side lies on x = rect.x0 over
/// [rect.y0, rect.y1), top to bottom, with trail(R) < rect.x1, one edge per
/// left neighbour of R (bottom to top) with newx = rect.x1.
bool atomize(WorkingPlanes& planes, tech::PlaneId plane, const db::Rect& rect, EdgeVisitor visit);

/// The four directions of outline tracing (Magic's GEO_NORTH ..).
enum class Heading : std::uint8_t { north, east, south, west };

/// GMASK_*: a set of headings.
using HeadingMask = std::uint8_t;
[[nodiscard]] constexpr HeadingMask heading_bit(Heading h) noexcept {
  return static_cast<HeadingMask>(1U << static_cast<unsigned>(h));
}
inline constexpr HeadingMask kAllHeadings = 0x0f;

/// One segment of a traced outline (Magic's Outline): its degenerate
/// rectangle, the tiles inside and outside it, the previous, current and
/// next directions, and the first inside and outside tiles of the next
/// segment.
struct OutlineSegment {
  db::Rect rect;
  StitchTile inside;
  StitchTile outside;
  Heading prev = Heading::north;
  Heading current = Heading::north;
  Heading next = Heading::north;
  StitchTile next_in;
  StitchTile next_out;
  tech::PlaneId plane = 0;
};

/// Returning true stops the trace.
using OutlineVisitor = util::FunctionRef<bool(const OutlineSegment&)>;

/// plowSrOutline: follows the boundary of the region of types `inside`
/// counter-clockwise from `start` (initial direction north or south), and
/// calls `visit` for each segment whose direction is in `mask`. The trace
/// runs until the visitor stops it, or until it would leave the plane.
void trace_outline(WorkingPlanes& planes, tech::PlaneId plane, db::Point start, const tech::TypeMask& inside,
                   Heading initial, HeadingMask mask, OutlineVisitor visit);

}  // namespace hefesto::plow
