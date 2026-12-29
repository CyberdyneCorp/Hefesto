// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The plowing edge queue (capability plow, "Edge queue ordering and
// merging"; openspec/changes/m12-plowing design D7): one bin per (plane,
// original x). Queuing clamps an edge's final position to x + the plow
// distance; cell edges (the cell plane, plane 0) keep one edge per use with
// the larger final position, prepended otherwise; paint edges are kept
// sorted by ybot with disjoint y-ranges, overlapping pieces split so each
// interval keeps the larger final position, and touching neighbours of the
// same types and final position merged during insertion. Plowing pops the
// leftmost bin, straightening the rightmost; ties go to the lowest plane.
//
// Ported from Magic VLSI 8.3.694 plow/PlowQueue.c:75-588 (plowQueueInit,
// plowQueueAdd, plowQueueLeftmost, plowQueueRightmost), Copyright (C) 1985,
// 1990 Regents of the University of California (see THIRD_PARTY_NOTICES.md).
//
// Owner: PLANE (openspec/changes/m12-plowing design D3).

#pragma once

#include <cstddef>
#include <cstdint>
#include <list>
#include <map>
#include <optional>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/tech/types.hpp"

namespace hefesto::plow {

/// The plane index of cell edges (Magic's PL_CELL).
inline constexpr tech::PlaneId kCellPlane = 0;

/// E_ISINITIAL: the edge was added by the plow itself.
inline constexpr std::uint8_t kEdgeInitial = 0x01;

/// An edge (Magic's Edge, plowInt.h): the vertical segment at original
/// position `x` over [ybot, ytop) between `ltype` and `rtype`, to be moved
/// to `newx`. A cell edge has `use` set (the index of the use in the working
/// planes) and lies on kCellPlane.
struct Edge {
  db::Coord x = 0;
  db::Coord newx = 0;
  db::Coord ybot = 0;
  db::Coord ytop = 0;
  tech::PlaneId plane = 0;
  tech::TileType ltype = tech::kSpace;
  tech::TileType rtype = tech::kSpace;
  std::uint8_t flags = 0;
  std::optional<std::size_t> use;

  friend bool operator==(const Edge&, const Edge&) = default;
};

class EdgeQueue {
 public:
  /// plowQueueInit: `distance` is the plow distance edges are clamped to.
  explicit EdgeQueue(db::Coord distance) noexcept : distance_(distance) {}

  /// plowQueueAdd. Returns whether the edge's final position was clamped
  /// (plowTooFar).
  bool add(Edge edge);

  /// plowQueueLeftmost / plowQueueRightmost: removes and returns the first
  /// edge of the leftmost (rightmost) non-empty bin over all planes, ties
  /// to the lowest plane index; nullopt when the queue is empty.
  [[nodiscard]] std::optional<Edge> pop_leftmost();
  [[nodiscard]] std::optional<Edge> pop_rightmost();

  [[nodiscard]] std::size_t size() const noexcept { return count_; }
  [[nodiscard]] bool empty() const noexcept { return count_ == 0; }
  [[nodiscard]] db::Coord distance() const noexcept { return distance_; }
  /// plowTooFar: how many queued edges were clamped.
  [[nodiscard]] std::size_t clamped() const noexcept { return too_far_; }

  /// The edges of bin (plane, x) in list order (tests and debugging).
  [[nodiscard]] std::vector<Edge> bin(tech::PlaneId plane, db::Coord x) const;

 private:
  using Bin = std::list<Edge>;
  using Plane = std::map<db::Coord, Bin>;

  void add_cell(Bin& bin, const Edge& edge);
  void add_paint(Bin& bin, const Edge& edge);
  [[nodiscard]] std::optional<Edge> pop(bool leftmost);

  db::Coord distance_;
  std::map<tech::PlaneId, Plane> planes_;  // ordered by plane index; empty bins are erased
  std::size_t count_ = 0;
  std::size_t too_far_ = 0;
};

}  // namespace hefesto::plow
