// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Path to paint conversion (capability router-maze "Path to paint
// conversion"): the found path is cleaned up (consecutive segments merged,
// close contacts fixed), painted into a scratch result cell plane by plane
// with the standard paint tables, and handed back as that cell's tiles.
// (Magic ref: mzrouter/mzMain.c:880-1250 MZCleanupPath, MZPaintPath,
// mzrouter/mzSubrs.c:589-651 MZGetContact, mzPaintContact)
//
// Owner: MZ.

#include <algorithm>
#include <cstdio>
#include <optional>
#include <cstdlib>

#include "hefesto/tech/technology.hpp"
#include "route/maze/engine.hpp"
#include "route/maze/text.hpp"

namespace hefesto::route::maze::detail {

namespace {

Orientation orientation_of(char orient) {
  switch (orient) {
    case 'H':
      return Orientation::horizontal;
    case 'V':
      return Orientation::vertical;
    case 'X':
      return Orientation::ud_contact;
    default:
      return Orientation::lr_contact;
  }
}

bool same_straight(char a, char b) {
  return (a == 'V' && b == 'V') || (a == 'H' && b == 'H');
}

}  // namespace

// Case 1 and case 2 of MZCleanupPath's second pass for the contact pair
// starting at chain[i+1] (n1) and chain[i+2] (n2).
void Engine::cleanup_close_contacts(std::vector<Path>& chain, std::size_t i) {
  for (std::size_t s = i + 3; s + 1 < chain.size(); ++s) {
    if (chain[s].layer != chain[s + 1].layer) {
      check_contact_pair(chain, i, s);
      return;
    }
  }
}

// The checks of cleanup_close_contacts against the next contact, which
// starts at chain[s].
void Engine::check_contact_pair(std::vector<Path>& chain, std::size_t i, std::size_t s) {
  Path& n1 = chain[i + 1];
  const Path& n2 = chain[i + 2];
  Path& spath = chain[s];
  const Path& cpath = chain[s + 1];
  const EngineType& c1 = contact_type(contact_between(n1.layer, n2.layer));
  int hdist = std::abs(n1.point.x - spath.point.x);
  int vdist = std::abs(n1.point.y - spath.point.y);
  if (cpath.layer == n1.layer && hdist < c1.width && vdist < c1.width && hdist > 0 && vdist > 0) {
    message("ROUTE-MZ-008", printf_text("Diagnostic:  Overlapping contacts (%d:%d) at %d %d", hdist, vdist,
                                   chain[i].point.x, chain[i].point.y));
    (n1.extend > kEcAll && n1.orient != 'C' ? spath : n1).orient = 'C';
    return;
  }
  hdist += c1.width;
  vdist += c1.width;
  const int spacing = c1.spacing[c1.type];
  if (hdist < spacing && vdist < spacing && hdist > 0 && vdist > 0) {
    message("ROUTE-MZ-008",
            printf_text("Diagnostic:  Contacts too close (%d:%d) at %d %d", hdist, vdist, n1.point.x, n1.point.y));
    const char mark = cpath.layer == n1.layer ? 'M' : 'N';
    for (std::size_t m = i + 1; m < s; ++m) {
      if (chain[m].orient != 'O') {
        chain[m].orient = mark;
      }
    }
  }
}

// One bend check of MZCleanupPath: the segment `seg` ending next to the
// contact at `contact_end` (route type `contact`) closer than the bloat is
// reported as type `<kase>.1` (below) .. `<kase>.4` (right of the contact).
void Engine::report_bend(db::Point at, const Path& seg, const Path& contact_end, std::size_t contact,
                         const char* kase) {
  const EngineType& rt = layer_type(seg.layer);
  const EngineType& ct = contact_type(contact);
  int length = 0;
  int kind = 0;
  if (seg.orient == 'V') {
    const bool above = seg.point.y > contact_end.point.y;
    length = above ? seg.point.y - contact_end.point.y - ct.width : contact_end.point.y - seg.point.y - rt.width;
    kind = above ? 1 : 2;
  } else {
    const bool beyond = seg.point.x > contact_end.point.x;
    length = beyond ? seg.point.x - contact_end.point.x - ct.width : contact_end.point.x - seg.point.x - rt.width;
    kind = beyond ? 3 : 4;
  }
  if (length > 0 && length < rt.bloat_top[ct.type]) {
    message("ROUTE-MZ-008", printf_text("Diagnostic:  Path needs fix for type %s.%d DRC error at (%d, %d) dist %d", kase,
                                        kind, at.x, at.y, length));
  }
}

// Cases 3a and 3b of MZCleanupPath: a bend next to a contact closer than
// the spacing is reported (Magic only reports it).
void Engine::cleanup_bend_checks(const std::vector<Path>& chain, std::size_t i) {
  const Path& path = chain[i];
  const Path& n1 = chain[i + 1];
  const Path& n2 = chain[i + 2];
  const Path& n3 = chain[i + 3];
  if (n2.orient == 'O' && n1.orient != 'O' && path.orient != 'O' && n1.orient != path.orient) {
    report_bend(path.point, n1, n2, contact_between(n2.layer, n3.layer), "3a");
  }
  if (n1.orient == 'O' && n2.orient != 'O' && n3.orient != 'O' && n2.orient != n3.orient) {
    report_bend(path.point, n2, n1, contact_between(n1.layer, path.layer), "3b");
  }
}

// MZCleanupPath on the path as a list from its head.
void Engine::cleanup_path(std::vector<Path>& chain) {
  std::vector<Path> merged;
  for (const Path& p : chain) {
    if (merged.empty() || !same_straight(merged.back().orient, p.orient)) {
      merged.push_back(p);
    }
  }
  chain = std::move(merged);
  for (std::size_t i = 0; i < chain.size(); ++i) {
    if (i + 2 < chain.size() && chain[i + 1].layer != chain[i + 2].layer) {
      cleanup_close_contacts(chain, i);
    }
    if (i + 3 < chain.size()) {
      cleanup_bend_checks(chain, i);
    }
  }
}

void Engine::paint_result(tech::TileType type, const db::Rect& r, tech::PlaneId plane) {
  db::PaintRow row{};
  for (std::size_t have = 0; have < row.size(); ++have) {
    row[have] = tech_->paint_result(plane, static_cast<tech::TileType>(have), type);
  }
  if (!r.is_null() && db::in_usable_plane(r)) {
    (void)result_planes_[plane].paint(r, row, db::PaintMerge::none);
  }
}

// mzPaintContact.
int Engine::paint_contact(const Path& path, const Path& prev) {
  const std::size_t ci = contact_between(path.layer, prev.layer);
  const EngineType& ct = contact_type(ci);
  db::Rect r{path.point.x, path.point.y, path.point.x + ct.width, path.point.y + ct.width};
  if (path.orient == 'X') {
    r.y1 = path.point.y + ct.length;
  } else if (path.orient == 'O') {
    r.x1 = path.point.x + ct.length;
  }
  if (!tech_->is_contact(ct.type)) {
    return ct.width;
  }
  if (path.orient != 'C') {
    for (std::size_t p = tech::kPlaneRHint + 1; p < result_planes_.size(); ++p) {
      if ((ct.planes & (tech::PlaneMask{1} << p)) != 0) {
        paint_result(ct.type, r, static_cast<tech::PlaneId>(p));
      }
    }
  } else {
    for (const std::size_t layer : {contacts_[ci].layer1, contacts_[ci].layer2}) {
      paint_result(layer_type(layer).type, r, layers_[layer].plane);
    }
  }
  return ct.width;
}

// MZPaintPath.
void Engine::paint_path(const std::vector<Path>& chain) {
  int cwidth = 0;
  std::optional<std::uint32_t> last_layer;
  for (std::size_t i = 0; i + 1 < chain.size(); ++i) {
    const Path& path = chain[i];
    const Path& prev = chain[i + 1];
    if (path.layer != prev.layer) {
      cwidth = paint_contact(path, prev);
      last_layer = path.layer;
      continue;
    }
    db::Rect r{std::min(path.point.x, prev.point.x), std::min(path.point.y, prev.point.y),
               std::max(path.point.x, prev.point.x), std::max(path.point.y, prev.point.y)};
    const int grow = path.orient == 'M' || path.orient == 'N' ? cwidth : layer_type(path.layer).width;
    r.x1 += grow;
    r.y1 += grow;
    paint_result(layer_type(path.layer).type, r, layers_[path.layer].plane);
    if (path.orient == 'M' && last_layer) {
      paint_result(layer_type(*last_layer).type, r, layers_[*last_layer].plane);
    }
  }
}

// The result cell's tiles in DBCellCopyPaint order.
void Engine::collect_paint() {
  tech::TypeMask paint = tech::TypeMask::all();
  paint.clear_type(tech::kSpace);
  for (std::size_t p = 0; p < result_planes_.size(); ++p) {
    result_planes_[p].enumerate(db::whole_plane(), paint, [&](const db::TileView& t) {
      result_.paint.push_back(PaintRect{t.type, t.area, static_cast<tech::PlaneId>(p)});
      return true;
    });
  }
}

void Engine::convert_path(PathId head) {
  std::vector<Path> chain;
  for (PathId id = head; id != kNoPath; id = paths_[id].back) {
    chain.push_back(paths_[id]);
    result_.path.push_back(PathPoint{paths_[id].point, layer_type(paths_[id].layer).type,
                                     orientation_of(paths_[id].orient)});
  }
  cleanup_path(chain);
  result_planes_.clear();
  result_planes_.resize(tech_->plane_count());
  paint_path(chain);
  collect_paint();
}

}  // namespace hefesto::route::maze::detail
