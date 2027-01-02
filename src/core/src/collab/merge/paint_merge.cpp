// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The per-plane paint merge (capability hefesto-collaboration-and-diff
// "Git-friendly workflow", merge helper, paint; Q-COLLAB-9;
// openspec/changes/m10-diff-collab design D7 step 3). For each plane P and
// side s, the changed area is the union over P's types of s's XOR with the
// base. The conflict region is where both sides changed P and disagree on
// some type of P; each connected component of it is one conflict. A type's
// result is the base with ours' changes applied wherever ours changed one
// of its planes, then theirs' changes wherever theirs changed one of its
// planes outside the conflict regions. A contact type takes part in every
// plane it has an image on, so stacked contacts are merged through their
// residues as written.
//
// `checkpaint`, the areas DRC still has to check, is merged the same way but
// never conflicts (Q-COLLAB-30).
//
// Triangles (`tri` records) are whole records (Q-COLLAB-23): each side's
// added or removed triangles count with their boxes in the changed area,
// and a triangle theirs added or removed inside a conflict region is not
// applied.
//
// Owner: MERGE.

#include <algorithm>
#include <cstddef>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/collab/regions/region.hpp"
#include "hefesto/tech/technology.hpp"
#include "merge_detail.hpp"

namespace hefesto::collab::merge_detail {

namespace {

using Region = std::vector<Box>;

/// The types merged together: a plane of the technology, or one type the
/// technology does not know, or kCheckPaint.
struct PlaneGroup {
  std::string name;
  std::vector<std::string> types;
  Region ours_changed;
  Region theirs_changed;
  Region conflict;
};

const TypePaint& paint_of(const Snapshot& s, const std::string& type) {
  static const TypePaint kNone;
  const auto it = s.paint.find(type);
  return it == s.paint.end() ? kNone : it->second;
}

Region symmetric(const Region& a, const Region& b) {
  return regions::unite(regions::subtract(a, b), regions::subtract(b, a));
}

// The boxes of the triangles present on one side only.
Region triangle_changes(const std::vector<Tri>& a, const std::vector<Tri>& b) {
  const std::set<Tri> sa(a.begin(), a.end());
  const std::set<Tri> sb(b.begin(), b.end());
  Region boxes;
  for (const Tri& t : sa) {
    if (!sb.contains(t)) {
      boxes.push_back(t.box);
    }
  }
  for (const Tri& t : sb) {
    if (!sa.contains(t)) {
      boxes.push_back(t.box);
    }
  }
  return regions::canonical(boxes);
}

// Where `a` and `b` differ on `type`.
Region type_change(const Snapshot& a, const Snapshot& b, const std::string& type) {
  const TypePaint& pa = paint_of(a, type);
  const TypePaint& pb = paint_of(b, type);
  return regions::unite(symmetric(pa.rects, pb.rects), triangle_changes(pa.tris, pb.tris));
}

Region group_change(const Snapshot& a, const Snapshot& b, const PlaneGroup& group) {
  Region out;
  for (const std::string& type : group.types) {
    out = regions::unite(out, type_change(a, b, type));
  }
  return out;
}

std::set<std::string> all_types(const Sides& sides) {
  std::set<std::string> out;
  for (const Snapshot* s : {&sides.base, &sides.ours, &sides.theirs}) {
    for (const auto& [type, paint] : s->paint) {
      out.insert(type);
    }
  }
  return out;
}

// Planes in the technology's order, then unknown types by name.
std::vector<PlaneGroup> plane_groups(const Sides& sides, const tech::Technology& tech) {
  std::map<tech::PlaneId, PlaneGroup> planes;
  std::vector<PlaneGroup> unknown;
  for (const std::string& type : all_types(sides)) {
    const auto found = tech.find_type(type);
    // On its own, although every technology has it on a plane (Q-COLLAB-30).
    const bool known = found.ok() && type != kCheckPaint;
    const tech::PlaneMask mask = known ? tech.type_planes(*found.id) : tech::PlaneMask{0};
    if (mask == 0) {
      unknown.push_back(PlaneGroup{type, {type}, {}, {}, {}});
      continue;
    }
    for (std::size_t p = 0; p < tech.plane_count() && p < 64; ++p) {
      if ((mask >> p) & 1U) {
        PlaneGroup& g = planes[static_cast<tech::PlaneId>(p)];
        g.name = std::string{tech.plane_name(static_cast<tech::PlaneId>(p))};
        g.types.push_back(type);
      }
    }
  }
  std::vector<PlaneGroup> out;
  for (auto& [id, group] : planes) {
    out.push_back(std::move(group));
  }
  out.insert(out.end(), unknown.begin(), unknown.end());
  return out;
}

void find_conflict_region(const Sides& sides, PlaneGroup& group) {
  group.ours_changed = group_change(sides.ours, sides.base, group);
  group.theirs_changed = group_change(sides.theirs, sides.base, group);
  const Region both = regions::intersect(group.ours_changed, group.theirs_changed);
  if (group.name == kCheckPaint) {
    return;  // never a conflict (Q-COLLAB-30)
  }
  group.conflict = both.empty() ? Region{} : regions::intersect(both, group_change(sides.ours, sides.theirs, group));
}

ConflictSide clipped(const Snapshot& s, const PlaneGroup& group, const Box& box) {
  ConflictSide side;
  const Region window{box};
  for (const std::string& type : group.types) {
    Region inside = regions::intersect(paint_of(s, type).rects, window);
    if (!inside.empty()) {
      side.paint[type] = std::move(inside);
    }
    for (const Tri& t : paint_of(s, type).tris) {
      if (!regions::intersect(window, Region{t.box}).empty()) {
        side.tris[type].push_back(t);
      }
    }
  }
  return side;
}

void report_conflicts(const Sides& sides, const PlaneGroup& group, std::vector<Conflict>& conflicts) {
  bool truncated = false;
  for (const regions::Component& c :
       regions::components(group.conflict, std::numeric_limits<std::size_t>::max(), truncated)) {
    conflicts.push_back(Conflict{"paint", group.name, c.box, clipped(sides.ours, group, c.box),
                                 clipped(sides.theirs, group, c.box), clipped(sides.base, group, c.box)});
  }
}

/// What a type takes from each side: the union of its planes' regions.
struct TypeMasks {
  Region ours_changed;
  Region theirs_changed;
  Region conflict;
};

std::map<std::string, TypeMasks> type_masks(const std::vector<PlaneGroup>& groups) {
  std::map<std::string, TypeMasks> out;
  for (const PlaneGroup& g : groups) {
    for (const std::string& type : g.types) {
      TypeMasks& m = out[type];
      m.ours_changed = regions::unite(m.ours_changed, g.ours_changed);
      m.theirs_changed = regions::unite(m.theirs_changed, g.theirs_changed);
      m.conflict = regions::unite(m.conflict, g.conflict);
    }
  }
  return out;
}

// `region` with `side`'s paint inside `mask`.
Region take(const Region& region, const Region& side, const Region& mask) {
  return regions::unite(regions::subtract(region, mask), regions::intersect(side, mask));
}

bool overlaps(const Region& region, const Box& box) {
  return !regions::intersect(region, Region{box}).empty();
}

std::vector<Tri> merge_triangles(const Sides& sides, const std::string& type, const Region& conflict) {
  const auto& b = paint_of(sides.base, type).tris;
  const auto& o = paint_of(sides.ours, type).tris;
  const auto& t = paint_of(sides.theirs, type).tris;
  const std::set<Tri> sb(b.begin(), b.end());
  const std::set<Tri> so(o.begin(), o.end());
  const std::set<Tri> st(t.begin(), t.end());
  std::set<Tri> every = sb;
  every.insert(so.begin(), so.end());
  every.insert(st.begin(), st.end());
  std::vector<Tri> out;
  for (const Tri& tri : every) {
    const bool in_base = sb.contains(tri);
    const bool in_ours = so.contains(tri);
    const bool in_theirs = st.contains(tri);
    bool keep = in_base;
    if (in_ours != in_base) {
      keep = in_ours;
    } else if (in_theirs != in_base && !overlaps(conflict, tri.box)) {
      keep = in_theirs;
    }
    if (keep) {
      out.push_back(tri);
    }
  }
  return out;
}

TypePaint merge_type(const Sides& sides, const std::string& type, const TypeMasks& m) {
  Region r = take(paint_of(sides.base, type).rects, paint_of(sides.ours, type).rects, m.ours_changed);
  const Region theirs_applied = regions::subtract(m.theirs_changed, m.conflict);
  r = take(r, paint_of(sides.theirs, type).rects, theirs_applied);
  if (type == kCheckPaint) {
    // Where both sides changed it, what either marks stays to be checked.
    const Region both = regions::intersect(m.ours_changed, m.theirs_changed);
    r = regions::unite(r, regions::intersect(paint_of(sides.ours, type).rects, both));
  }
  return TypePaint{std::move(r), merge_triangles(sides, type, m.conflict)};
}

}  // namespace

void merge_paint(const Sides& sides, const tech::Technology& tech, Snapshot& result,
                 std::vector<Conflict>& conflicts) {
  std::vector<PlaneGroup> groups = plane_groups(sides, tech);
  for (PlaneGroup& g : groups) {
    find_conflict_region(sides, g);
    report_conflicts(sides, g, conflicts);
  }
  for (const auto& [type, masks] : type_masks(groups)) {
    TypePaint merged = merge_type(sides, type, masks);
    if (!merged.rects.empty() || !merged.tris.empty()) {
      result.paint[type] = std::move(merged);
    }
  }
}

}  // namespace hefesto::collab::merge_detail
