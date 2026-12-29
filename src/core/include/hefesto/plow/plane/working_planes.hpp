// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The plowing working planes (capability plow, "Working representation and
// final geometry", "Incremental loading of the working planes";
// openspec/changes/m12-plowing design D7, J2, Q-LEGACY-105).
//
// A plow in direction D works in the canonical frame, where the plow moves
// to +x: the edit cell's paint is copied through T_D (Magic's plowYankTrans:
// east identity, north 90, west 180, south 270) into one scratch plane per
// paint plane, as the database's maximal-horizontal-strip decomposition. The
// whole edit cell is loaded, its bounding box grown by H and joined with the
// area the plow needs, in both magic-compat modes (Q-LEGACY-105). Subcell
// uses appear only as their bounding boxes (the cell plane). Every tile
// carries its final left coordinate, trail(T), in its client slot (unset:
// left(T)); lead(T) = trail(TR(T)). move_edge() is Magic's plowMoveEdge: the
// tiles along a moved edge are split and merged with split_y and join_y of
// db::StitchEditor, so the tiling follows Magic's.
//
// Ported from Magic VLSI 8.3.694 plow/PlowMain.c:1832-2042 (plowMoveEdge,
// plowSplitY, plowMergeTop, plowMergeBottom, plowSetTrans), plowInt.h:160-170
// (TRAILING, LEADING), Copyright (C) 1985, 1990 Regents of the University of
// California (see THIRD_PARTY_NOTICES.md).
//
// Owner: PLANE (openspec/changes/m12-plowing design D3).

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/db/plane.hpp"
#include "hefesto/db/transform.hpp"
#include "hefesto/plow/queue/edge_queue.hpp"
#include "hefesto/tech/types.hpp"

namespace hefesto::db {
class CellDef;
}

namespace hefesto::plow {

/// The four plow directions (Magic's GEO_NORTH .. GEO_WEST as plowSetTrans
/// takes them).
enum class PlowDirection : std::uint8_t { north, south, east, west };

/// plowYankTrans: edit-cell coordinates to the canonical frame.
[[nodiscard]] db::Transform to_canonical(PlowDirection direction) noexcept;
/// plowInverseTrans: the canonical frame back to edit-cell coordinates.
[[nodiscard]] db::Transform from_canonical(PlowDirection direction) noexcept;

/// A subcell use as the cell plane sees it: its bounding box in the
/// canonical frame.
struct WorkingUse {
  std::size_t index = 0;  // position in CellDef::uses()
  std::string id;
  db::Rect box;
  bool locked = false;

  friend bool operator==(const WorkingUse&, const WorkingUse&) = default;
};

/// One rectangle of the final geometry of a plane.
struct FinalRect {
  tech::TileType type = tech::kSpace;
  db::Rect area;

  friend bool operator==(const FinalRect&, const FinalRect&) = default;
};

class WorkingPlanes {
 public:
  /// Loads `def`'s paint and uses into the canonical frame of `direction`:
  /// the cell's bounding box joined with `needed` (an area in the
  /// canonical frame, e.g. the plow rectangle; a null rectangle adds
  /// nothing), grown by `halo` on every side.
  WorkingPlanes(const db::CellDef& def, std::size_t plane_count, PlowDirection direction, const db::Rect& needed,
                db::Coord halo);
  ~WorkingPlanes();
  WorkingPlanes(WorkingPlanes&&) noexcept;
  WorkingPlanes& operator=(WorkingPlanes&&) noexcept;
  WorkingPlanes(const WorkingPlanes&) = delete;
  WorkingPlanes& operator=(const WorkingPlanes&) = delete;

  [[nodiscard]] PlowDirection direction() const noexcept { return direction_; }
  /// The loaded area and the cell's bounding box (plowCellBbox), canonical.
  [[nodiscard]] const db::Rect& loaded_area() const noexcept { return loaded_; }
  [[nodiscard]] const db::Rect& cell_bbox() const noexcept { return cell_bbox_; }
  /// Whether non-Manhattan paint lies in the loaded area (Q-LEGACY-50:
  /// the engine then refuses with PLOW-SPLIT-001).
  [[nodiscard]] bool has_split_tiles() const noexcept { return has_split_; }

  [[nodiscard]] std::size_t plane_count() const noexcept { return planes_.size(); }
  /// The working plane `plane` (paint planes only; the built-in planes and
  /// the cell plane hold nothing).
  [[nodiscard]] db::Plane& plane(tech::PlaneId plane) { return planes_.at(plane); }
  [[nodiscard]] const db::Plane& plane(tech::PlaneId plane) const { return planes_.at(plane); }
  [[nodiscard]] const std::vector<WorkingUse>& uses() const noexcept { return uses_; }

  /// TRAILING and LEADING of the tile holding the unit square at `p` of
  /// `plane`.
  [[nodiscard]] db::Coord trail_at(tech::PlaneId plane, db::Point p);
  [[nodiscard]] db::Coord lead_at(tech::PlaneId plane, db::Point p);

  /// plowMoveEdge: moves paint edge `edge` (after its rules were applied).
  void move_edge(const Edge& edge);

  /// The final geometry of `plane` over the loaded area: for every
  /// non-space tile, [trail, lead] x [bottom, top] with its type, in tile
  /// enumeration order.
  [[nodiscard]] std::vector<FinalRect> final_geometry(tech::PlaneId plane);

 private:
  void load_paint(const db::CellDef& def);
  void load_uses(const db::CellDef& def);

  PlowDirection direction_;
  db::Transform to_canonical_;
  db::Rect cell_bbox_;
  db::Rect loaded_;
  bool has_split_ = false;
  std::vector<db::Plane> planes_;
  std::vector<WorkingUse> uses_;
};

}  // namespace hefesto::plow
