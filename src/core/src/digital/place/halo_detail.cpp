// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The halo check (digital/place/halo_detail.hpp).
//
// Owner: PLACE (m10-digital-flow round 1, task 5.2).

#include "digital/place/halo_detail.hpp"

#include <algorithm>
#include <set>
#include <tuple>

#include "hefesto/connect/search.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/db/label.hpp"
#include "hefesto/db/plane.hpp"
#include "hefesto/db/transform.hpp"
#include "hefesto/tech/technology.hpp"

namespace hefesto::digital::place_detail {

namespace {

using TileKey = std::tuple<tech::PlaneId, db::Coord, db::Coord, db::Coord, db::Coord, tech::TileType>;

TileKey key_of(tech::PlaneId plane, const db::TileView& t) {
  return {plane, t.area.x0, t.area.y0, t.area.x1, t.area.y1, t.type};
}

/// The parent tiles connected to any port of a block instance.
class PortNet final : public connect::NetVisitor {
 public:
  explicit PortNet(std::set<TileKey>& out) : out_(out) {}
  bool on_tile(const connect::NetTile& tile) override {
    out_.insert(key_of(tile.plane, tile.tile));
    return true;
  }

 private:
  std::set<TileKey>& out_;
};

void add_port_nets(const db::CellDef& parent, const tech::Technology& tech, const db::CellUse& use,
                   bool magic_compat, std::set<TileKey>& out) {
  connect::SearchOptions options;
  options.magic_compat = magic_compat;
  for (const db::Label& l : use.def->labels()) {
    if (!l.is_port()) {
      continue;
    }
    db::Rect area = db::apply(use.transform, l.rect);
    area = area.is_null() ? db::expand(area, 1) : area;
    tech::TypeMask types = tech.connects_to(l.type);
    if (l.type == tech::kSpace) {
      types = tech::TypeMask::all();
      types.clear_type(tech::kSpace);
    }
    PortNet visit{out};
    (void)connect::search_flat(parent, tech, connect::SearchStart{area, types}, options, visit);
  }
}

db::Rect clip(const db::Rect& a, const db::Rect& b) {
  return db::Rect{std::max(a.x0, b.x0), std::max(a.y0, b.y0), std::min(a.x1, b.x1), std::min(a.y1, b.y1)};
}

void scan_instance(const db::CellDef& parent, const tech::Technology& tech, const tech::TypeMask& routing,
                   const HaloInstance& inst, const std::set<TileKey>& connected, std::vector<HaloHit>& out) {
  const db::Rect box = inst.box;
  const db::Rect grown = halo_outline(inst);
  for (tech::PlaneId p = 0; p < tech.plane_count(); ++p) {
    parent.plane(p).enumerate(grown, routing, [&](const db::TileView& t) {
      if (db::overlap(t.area, grown) && !db::surround(box, t.area) && !connected.contains(key_of(p, t))) {
        out.push_back(HaloHit{inst.use->id, clip(t.area, grown)});
      }
      return true;
    });
  }
}

}  // namespace

db::Rect halo_outline(const HaloInstance& instance) {
  return db::expand(instance.box, instance.halo);
}

std::vector<HaloHit> halo_hits(const db::CellDef& parent, const tech::Technology& tech, const tech::TypeMask& routing,
                               const std::vector<HaloInstance>& instances, bool magic_compat) {
  std::vector<HaloHit> out;
  for (const HaloInstance& inst : instances) {
    if (inst.use == nullptr || inst.halo <= 0) {
      continue;
    }
    std::set<TileKey> connected;
    add_port_nets(parent, tech, *inst.use, magic_compat, connected);
    scan_instance(parent, tech, routing, inst, connected, out);
  }
  return out;
}

}  // namespace hefesto::digital::place_detail
