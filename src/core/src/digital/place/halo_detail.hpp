// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The halo check of digital-flow-mixed-signal "Placement halo and
// keep-out" (design D7): parent paint on a routing layer inside an
// instance's halo ring (its bounding box grown by the halo, the box itself
// excluded) that is not connected to one of the block's ports. Connection
// is layout-connectivity "Connectivity within one cell" from each port's
// geometry placed in the parent. The block's interior is never searched.
//
// Owner: PLACE (m10-digital-flow round 1, task 5.2).

#pragma once

#include <string>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/tech/types.hpp"

namespace hefesto::db {
class CellDef;
struct CellUse;
}  // namespace hefesto::db

namespace hefesto::tech {
class Technology;
}

namespace hefesto::digital::place_detail {

/// One block instance, its box in parent coordinates (the block's LEF box
/// placed) and its halo in internal units (> 0 to be checked).
struct HaloInstance {
  const db::CellUse* use = nullptr;
  db::Coord halo = 0;
  db::Rect box;
};

/// A parent tile inside a halo: the part of it inside the grown box.
struct HaloHit {
  std::string instance;
  db::Rect area;

  friend bool operator==(const HaloHit&, const HaloHit&) = default;
};

/// The hits in instance order, then plane and tile enumeration order.
[[nodiscard]] std::vector<HaloHit> halo_hits(const db::CellDef& parent, const tech::Technology& tech,
                                             const tech::TypeMask& routing, const std::vector<HaloInstance>& instances,
                                             bool magic_compat);

/// The outline of an instance's halo: its box grown by the halo.
[[nodiscard]] db::Rect halo_outline(const HaloInstance& instance);

}  // namespace hefesto::digital::place_detail
