// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Layout read access of the maze engine (see layout.hpp).
//
// Owner: MZ.

#include "route/maze/layout.hpp"

#include "hefesto/db/array_overlap.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/db/transform.hpp"
#include "hefesto/db/use_index.hpp"

namespace hefesto::route::maze::detail {

namespace {

// A use is searched below when the view expands it; crafted hierarchies
// deeper than db::kMaxSearchDepth are cut there (no recursion overflow).
bool expanded(const LayoutView& view, const db::CellUse& use, int depth) {
  if (static_cast<std::size_t>(depth) >= db::kMaxSearchDepth) {
    return false;
  }
  if (view.expanded) {
    return view.expanded(use);
  }
  return depth <= view.expansion_depth;
}

// Calls `body(use, element transform to root)` for every array element of
// every use of `def` overlapping `local_area` (DBCellSrArea: the use
// index's BPE_OVERLAP order, elements by row then column).
template <typename Body>
void for_each_element(const db::CellDef& def, const db::Transform& to_root, const db::Rect& local_area, Body&& body) {
  std::vector<db::CellUse*> found;
  db::uses_overlapping(def, local_area, [&](db::CellUse& use) {
    found.push_back(&use);
    return true;
  });
  for (const db::CellUse* use : found) {
    if (use->def == nullptr) {
      continue;
    }
    const db::ElementRange range = db::array_overlap(*use, local_area);
    for (std::int32_t y = range.ylo; y <= range.yhi; ++y) {
      for (std::int32_t x = range.xlo; x <= range.xhi; ++x) {
        body(*use, db::compose(to_root, db::element_transform(*use, x, y)));
      }
    }
  }
}

struct TileWalker {
  const LayoutView& view;
  const tech::TypeMask& types;
  util::FunctionRef<void(const LayoutTile&)> visit;

  void paint_of(const db::CellDef& def, const db::Transform& to_root, const db::Rect& local_area) const {
    for (std::size_t p = tech::kPlaneDrcCheck; p < def.plane_count(); ++p) {
      const auto plane = static_cast<tech::PlaneId>(p);
      def.plane(plane).enumerate(local_area, types, [&](const db::TileView& t) {
        visit(LayoutTile{db::canonical(db::apply(to_root, t.area)), t.type, &def, plane, t.area});
        return true;
      });
    }
  }

  void walk(const db::CellDef& def, const db::Transform& to_root, const db::Rect& root_area, int depth,
            bool top_only) const {
    const db::Rect local_area = db::canonical(db::apply(db::invert(to_root), root_area));
    paint_of(def, to_root, local_area);
    if (top_only) {
      return;
    }
    for_each_element(def, to_root, local_area, [&](const db::CellUse& u, const db::Transform& t) {
      if (expanded(view, u, depth + 1)) {
        walk(*u.def, t, root_area, depth + 1, false);
      }
    });
  }
};

struct UseWalker {
  const LayoutView& view;
  util::FunctionRef<void(const db::CellUse&, const db::Rect&)> visit;

  void walk(const db::CellDef& def, const db::Transform& to_root, const db::Rect& root_area, int depth) const {
    const db::Rect local_area = db::canonical(db::apply(db::invert(to_root), root_area));
    for_each_element(def, to_root, local_area, [&](const db::CellUse& u, const db::Transform& t) {
      if (expanded(view, u, depth + 1)) {
        walk(*u.def, t, root_area, depth + 1);
      } else {
        visit(u, db::canonical(db::apply(t, u.def->bbox())));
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
  const TileWalker w{view, types, visit};
  w.walk(*view.root, db::kIdentity, area, 0, top_only);
}

void search_unexpanded_uses(const LayoutView& view, const db::Rect& area,
                            util::FunctionRef<void(const db::CellUse&, const db::Rect&)> visit) {
  if (view.root == nullptr || area.x0 > area.x1 || area.y0 > area.y1) {
    return;
  }
  const UseWalker w{view, visit};
  w.walk(*view.root, db::kIdentity, area, 0);
}

}  // namespace hefesto::route::maze::detail
