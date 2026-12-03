// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Contact extension and walk extension (capability router-maze "Contact
// extension", "Walk extension"). Q-LEGACY-91 (replicate): the distance to
// the previous contact is checked only against a contact of the same type.
// (Magic ref: mzrouter/mzSearch.c:800-1210 mzExtendViaLRContacts,
// mzExtendViaUDContacts, mzrouter/mzWalk.c)
//
// Owner: MZ.

#include <algorithm>
#include <cstdlib>

#include "route/maze/engine.hpp"

namespace hefesto::route::maze::detail {

// mzExtendViaLRContacts (lr) / mzExtendViaUDContacts: the previous contact
// of the kind being placed and the distance to the last bend.
ContactContext Engine::make_contact_context(PathId id, bool lr) const {
  const Path& path = paths_[id];
  const char kind = lr ? 'O' : 'X';
  ContactContext ctx;
  PathId s = id;
  while (paths_[s].back != kNoPath && paths_[s].orient != kind) {
    s = paths_[s].back;
  }
  if (paths_[s].back != kNoPath) {
    ctx.last_pos = paths_[s].point;
    ctx.last_type = contact_type(contact_between(paths_[s].layer, paths_[paths_[s].back].layer)).type;
  }
  if (path.orient != 'V' && path.orient != 'H') {
    return ctx;
  }
  PathId b = path.back;
  while (b != kNoPath && paths_[b].orient == path.orient) {
    b = paths_[b].back;
  }
  const char other = path.orient == 'V' ? 'H' : 'V';
  if (b != kNoPath && paths_[b].orient == other) {
    ctx.bend = path.orient == 'V' ? paths_[b].point.y - path.point.y : paths_[b].point.x - path.point.x;
  }
  if (ctx.bend < 0) {
    ctx.bend += layer_type(path.layer).width;
  }
  return ctx;
}

// Whether contact `ci` cannot be placed at the end of `path`: inactive,
// blocked, too short, too close to the previous contact of its type
// (Q-LEGACY-91) or too close to the last bend.
bool Engine::contact_rejected(std::size_t ci, const ContactContext& ctx, const Path& path, bool lr) const {
  const EngineType& ct = contact_type(ci);
  const db::Point p = path.point;
  if (!ct.active || !layer_active(other_layer(ci, path.layer))) {
    return true;
  }
  const StripTile tp = (lr ? ct.h : ct.v).at(p);
  if (tp.type != kFree && tp.type != kSameNode) {
    return true;
  }
  if ((lr ? tp.r.x1 - p.x : tp.r.y1 - p.y) <= ct.length - ct.width) {
    return true;
  }
  if (ct.type == ctx.last_type) {
    const int d = ct.spacing[ctx.last_type] + ct.width;
    if (std::abs(p.x - ctx.last_pos.x) < d && std::abs(p.y - ctx.last_pos.y) < d) {
      return true;
    }
  }
  if (ctx.bend == 0) {
    return false;
  }
  const int s_layer = ct.spacing[layer_type(path.layer).type];
  return (ctx.bend > ct.width && ctx.bend < ct.width + s_layer) || (ctx.bend < 0 && ctx.bend > -s_layer);
}

std::size_t Engine::contact_between(std::uint32_t layer, std::uint32_t prev_layer) const {
  for (const std::size_t ci : layers_[layer].contacts) {
    if (contacts_[ci].layer1 == prev_layer || contacts_[ci].layer2 == prev_layer) {
      return ci;
    }
  }
  return layers_[layer].contacts.empty() ? 0 : layers_[layer].contacts.back();
}

// mzExtendViaLRContacts (lr) / mzExtendViaUDContacts.
void Engine::extend_via_contacts(PathId id, bool lr) {
  const Path path = paths_[id];
  const ContactContext ctx = make_contact_context(id, lr);
  // add_point grows paths_ only; the layers are fixed during the search.
  for (const std::size_t ci : layers_[path.layer].contacts) {
    if (contact_rejected(ci, ctx, path, lr)) {
      continue;
    }
    const std::size_t other = other_layer(ci, path.layer);
    const tech::TileType label = (lr ? layer_type(other).h : layer_type(other).v).type_at(path.point);
    const std::uint32_t code = walk_code(label);
    if (code != 0) {
      add_point(id, path.point, other, lr ? 'O' : 'X', code, contacts_[ci].cost);
    }
  }
}

// mzWalkRight / Left / Up / Down: one complete path out of the walk.
void Engine::walk_straight(PathId id, std::uint32_t code) {
  const Path path = paths_[id];
  const bool horizontal = code == kEcWalkRight || code == kEcWalkLeft;
  const StripTile walk = (horizontal ? layer_type(path.layer).h : layer_type(path.layer).v).at(path.point);
  db::Point to = path.point;
  switch (code) {
    case kEcWalkRight:
      to.x = walk.r.x1;
      break;
    case kEcWalkLeft:
      to.x = walk.r.x0 - 1;
      break;
    case kEcWalkUp:
      to.y = walk.r.y1;
      break;
    default:
      to.y = walk.r.y0 - 1;
      break;
  }
  const EngineLayer& l = layers_[path.layer];
  const bool rotated = (horizontal ? v_rotate_ : h_rotate_).type_at(path.point) != kFree;
  const int rate = horizontal != rotated ? l.h_cost : l.v_cost;
  const db::Coord lo = horizontal ? std::min(path.point.x, to.x) : std::min(path.point.y, to.y);
  const db::Coord hi = horizontal ? std::max(path.point.x, to.x) : std::max(path.point.y, to.y);
  const db::Point low = horizontal ? db::Point{lo, path.point.y} : db::Point{path.point.x, lo};
  const Cost cost = sat_add(sat_mul(Cost{hi} - lo, rate), hint_cost(path.layer, low, hi, horizontal));
  add_point(id, to, path.layer, horizontal ? 'H' : 'V', kEcComplete, cost);
}

namespace {

// Whether contact `c` (route type `ct`) can finish a contact walk from `p`
// on `layer`: active, joining the walk's side, not blocked at `p` and long
// enough for the walk tile `walk`.
bool walk_contact_fits(const EngineContact& c, const EngineType& ct, const StripTile& walk, std::size_t layer,
                       db::Point p, bool lr) {
  const tech::TileType below = lr ? kBelowLrWalk : kBelowUdWalk;
  const tech::TileType above = lr ? kAboveLrWalk : kAboveUdWalk;
  if (!ct.active || (walk.type == below && c.layer1 != layer) || (walk.type == above && c.layer2 != layer)) {
    return false;
  }
  if ((lr ? ct.h : ct.v).type_at(p) == kBlocked) {
    return false;
  }
  return (lr ? walk.r.x1 - p.x : walk.r.y1 - p.y) > ct.length - ct.width;
}

}  // namespace

// mzWalkLRContact (lr) / mzWalkUDContact: the first contact (contact
// order) that fits the walk and joins the walk's layer to the destination.
void Engine::walk_contact(PathId id, bool lr) {
  const Path path = paths_[id];
  const StripTile walk = (lr ? layer_type(path.layer).h : layer_type(path.layer).v).at(path.point);
  for (const EngineContact& c : contacts_) {
    if (walk_contact_fits(c, types_[c.rt], walk, path.layer, path.point, lr)) {
      const std::size_t other = c.layer1 != path.layer ? c.layer1 : c.layer2;
      add_point(id, path.point, other, lr ? 'O' : 'X', kEcComplete, c.cost);
      return;
    }
  }
}

}  // namespace hefesto::route::maze::detail
