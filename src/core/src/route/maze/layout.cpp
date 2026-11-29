// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Layout read access of the maze engine (see layout.hpp).
//
// Owner: MZ.

#include "route/maze/layout.hpp"

#include <algorithm>

#include "hefesto/db/hierarchy.hpp"
#include "hefesto/db/transform.hpp"

namespace hefesto::route::maze::detail {

namespace {

struct Walker {
  const LayoutView& view;
  const tech::TypeMask* types = nullptr;
  util::FunctionRef<void(const LayoutTile&)>* tile_visit = nullptr;
  util::FunctionRef<void(const db::CellUse&, const db::Rect&)>* use_visit = nullptr;

  void paint_of(const db::CellDef& def, const db::Transform& to_root, const db::Rect& area) const {
    const db::Rect local_area = db::canonical(db::apply(db::invert(to_root), area));
    for (std::size_t p = tech::kPlaneDrcCheck; p < def.plane_count(); ++p) {
      const auto plane = static_cast<tech::PlaneId>(p);
      def.plane(plane).enumerate(local_area, *types, [&](const db::TileView& t) {
        (*tile_visit)(LayoutTile{db::canonical(db::apply(to_root, t.area)), t.type, &def, plane, t.area});
        return true;
      });
    }
  }

  // Calls `body(use, element transform to root, element bbox in root)` for
  // every array element of every use of `def` overlapping `area`.
  template <typename Body>
  static void elements(const db::CellDef& def, const db::Transform& to_root, const db::Rect& area, Body&& body) {
    for (const auto& use : def.uses()) {
      if (use == nullptr || use->def == nullptr) {
        continue;
      }
      const db::CellUse& u = *use;
      const std::int32_t x_lo = std::min(u.array.xlo, u.array.xhi);
      const std::int32_t x_hi = std::max(u.array.xlo, u.array.xhi);
      const std::int32_t y_lo = std::min(u.array.ylo, u.array.yhi);
      const std::int32_t y_hi = std::max(u.array.ylo, u.array.yhi);
      for (std::int32_t y = y_lo; y <= y_hi; ++y) {
        for (std::int32_t x = x_lo; x <= x_hi; ++x) {
          const db::Transform t = db::compose(to_root, db::element_transform(u, x, y));
          const db::Rect bbox = db::canonical(db::apply(t, u.def->bbox()));
          if (db::overlap(bbox, area)) {
            body(u, t, bbox);
          }
        }
      }
    }
  }

  void tiles(const db::CellDef& def, const db::Transform& to_root, const db::Rect& area, int depth,
             bool top_only) const {
    paint_of(def, to_root, area);
    if (top_only) {
      return;
    }
    elements(def, to_root, area, [&](const db::CellUse& u, const db::Transform& t, const db::Rect&) {
      if (depth + 1 <= view.expansion_depth) {
        tiles(*u.def, t, area, depth + 1, false);
      }
    });
  }

  void cells(const db::CellDef& def, const db::Transform& to_root, const db::Rect& area, int depth) const {
    elements(def, to_root, area, [&](const db::CellUse& u, const db::Transform& t, const db::Rect& bbox) {
      if (depth + 1 <= view.expansion_depth) {
        cells(*u.def, t, area, depth + 1);
      } else {
        (*use_visit)(u, bbox);
      }
    });
  }
};

}  // namespace

void search_tiles(const LayoutView& view, const db::Rect& area, const tech::TypeMask& types, bool top_only,
                  util::FunctionRef<void(const LayoutTile&)> visit) {
  if (view.root == nullptr || area.x0 > area.x1 || area.y0 > area.y1) {
    return;
  }
  Walker w{view, &types, &visit, nullptr};
  w.tiles(*view.root, db::kIdentity, area, 0, top_only);
}

void search_unexpanded_uses(const LayoutView& view, const db::Rect& area,
                            util::FunctionRef<void(const db::CellUse&, const db::Rect&)> visit) {
  if (view.root == nullptr || area.x0 > area.x1 || area.y0 > area.y1) {
    return;
  }
  Walker w{view, nullptr, nullptr, &visit};
  w.cells(*view.root, db::kIdentity, area, 0);
}

}  // namespace hefesto::route::maze::detail
