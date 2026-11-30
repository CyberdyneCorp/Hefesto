// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Painting the estimate plane before it is cut and costed (capability
// router-maze "Cost estimation", steps 1-3; estimate.cpp does the rest).
// (Magic ref: mzrouter/mzEstimate.c:201-330 mzBuildEstimate,
// mzProcessDestEstFunc, mzDestTileEstFunc, mzAddSubcellEstFunc,
// mzAddFenceEstFunc)
//
// Owner: MZ.

#include <algorithm>

#include "hefesto/db/cell.hpp"
#include "route/maze/engine.hpp"
#include "route/maze/layout.hpp"

namespace hefesto::route::maze::detail {

// Step 3: destination tiles of each destination area (and the walks
// leading to them, which cut holes).
void Engine::paint_estimate_dests(StripPlane& plane) const {
  tech::TypeMask mask;
  for (const tech::TileType t : {kDestArea, kLeftWalk, kRightWalk, kTopWalk, kBottomWalk}) {
    mask.set(t);
  }
  const db::PaintRow dest_row = max_row(kEstDest);
  const db::PaintRow erase_row = max_row(kFree);
  for (const Term& d : dest_area_tiles()) {
    const std::size_t ti = active_type_of(d.type);
    if (ti == static_cast<std::size_t>(-1)) {
      continue;
    }
    std::vector<StripTile> tiles;
    types_[ti].h.enumerate(db::expand(d.rect, max_walk_), mask, [&](const StripTile& t) {
      tiles.push_back(t);
      return true;
    });
    for (const StripTile& t : tiles) {
      plane.paint(t.r, t.type == kDestArea ? dest_row : erase_row);
    }
  }
}

// mzBuildEstimate.
void Engine::build_estimate() {
  StripPlane painted(false);
  if (req_.style.estimate) {
    const bool opaque = std::none_of(active_layers_.begin(), active_layers_.end(),
                                     [&](std::size_t li) { return layer_type(li).spacing[kSubcell] < 0; });
    if (opaque) {
      const db::PaintRow row = max_row(kEstSubcell);
      search_unexpanded_uses(req_.layout, clip(bounds_, cell_bbox_),
                             [&](const db::CellUse&, const db::Rect& bbox) { painted.paint(bbox, row); });
    }
    tech::TypeMask fence;
    if (inside_fence_) {
      fence.set(kFree);
    } else {
      fence = tech::TypeMask::all();
      fence.clear_type(kFree);
    }
    std::vector<db::Rect> tiles;
    h_fence_.enumerate(bounds_, fence, [&](const StripTile& t) {
      tiles.push_back(t.r);
      return true;
    });
    const db::PaintRow row = max_row(kEstFence);
    for (const db::Rect& r : tiles) {
      painted.paint(r, row);
    }
  }
  paint_estimate_dests(painted);
  int space_h = kIntMax;
  int space_v = kIntMax;
  for (std::size_t li = 0; li < layers_.size(); ++li) {
    if (layer_active(li)) {
      space_h = std::min(space_h, layers_[li].h_cost);
      space_v = std::min(space_v, layers_[li].v_cost);
    }
  }
  estimate_.build(painted, space_h, space_v, bounds_);
  estimate_bytes_ = estimate_.bytes();  // the plane is fixed from here on
  if (req_.controls.keep_estimates) {
    result_.estimates = estimate_.tiles();
  }
}

}  // namespace hefesto::route::maze::detail
