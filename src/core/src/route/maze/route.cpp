// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// route::maze::route and copy_result (capability router-maze "Maze router
// engine interface").
//
// Owner: MZ.

#include "hefesto/route/maze/route.hpp"

#include <algorithm>

#include "hefesto/db/cell.hpp"
#include "hefesto/db/paint.hpp"
#include "hefesto/tech/technology.hpp"
#include "route/maze/engine.hpp"

namespace hefesto::route::maze {

namespace detail {

// MZInitRoute, the destinations and starts (irRoute's order), MZRoute and
// the conversion of the best path.
RouteResult Engine::run() {
  init_route();
  for (const DestArea& d : req_.dests) {
    add_dest(d.area, d.type);
  }
  for (const StartTerm& s : req_.starts) {
    add_start(s.point, s.type);
  }
  if (prepare_search()) {
    search_and_convert();
  }
  return std::move(result_);
}

}  // namespace detail

RouteResult route(const RouteRequest& request) {
  if (request.layout.root == nullptr || request.layout.technology == nullptr || request.style.types.empty()) {
    RouteResult result;
    result.code = ResultCode::failure;
    result.messages.push_back(diag::make("ROUTE-MZ-001", "No layout, technology or route type to route with."));
    return result;
  }
  return detail::Engine(request).run();
}

diag::Status copy_result(const RouteResult& result, const tech::Technology& tech, const db::Transform& to_target,
                         db::CellDef& target) {
  if (result.paint.empty()) {
    return diag::Done{};
  }
  db::CellDef scratch("__mz_result", tech.plane_count());
  db::Rect bbox = result.paint.front().rect;
  for (const PaintRect& p : result.paint) {
    db::PaintRow row{};
    for (std::size_t have = 0; have < row.size(); ++have) {
      row[have] = tech.paint_result(p.plane, static_cast<tech::TileType>(have), p.type);
    }
    if (p.plane >= scratch.plane_count()) {
      continue;
    }
    if (auto status = scratch.plane(p.plane).paint(p.rect, row, db::PaintMerge::none); !status.ok()) {
      return status;
    }
    bbox = db::include(bbox, p.rect);
  }
  return db::copy_paint(scratch, bbox, to_target, target, tech);
}

}  // namespace hefesto::route::maze
